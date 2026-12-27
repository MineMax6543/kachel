// SPDX-License-Identifier: GPL-3.0-or-later
//! The WebSocket endpoint that plugins and their settings pages connect to.
//!
//! Any local program or web page can reach a loopback port, so a connection is only accepted
//! after it registers with an ID handed out by `expect`.
//!
//! Connections are served in the background. What they receive goes into the inbox, and the
//! server itself only looks at it when the owner takes it out. So once the owner has forgotten
//! a peer, nothing of it can turn up any more.

use std::collections::{BTreeSet, HashMap};
use std::io;
use std::net::{Ipv4Addr, SocketAddr};
use std::sync::Arc;
use std::time::Duration;

use futures_util::{SinkExt, StreamExt};
use serde_json::Value;
use tokio::net::{TcpListener, TcpStream};
use tokio::runtime::Runtime;
use tokio::sync::mpsc::{self, UnboundedReceiver, UnboundedSender};
use tokio::time::{Instant, sleep, sleep_until, timeout, timeout_at};
use tokio_tungstenite::tungstenite::Message;
use tokio_tungstenite::tungstenite::protocol::frame::coding::CloseCode;
use tokio_tungstenite::tungstenite::protocol::{CloseFrame, WebSocketConfig};

use crate::json::{self, Lenient, Object};
use crate::system::wake::Wake;

const REGISTRATION_TIMEOUT: Duration = Duration::from_secs(if cfg!(test) { 1 } else { 10 });
/// How long a peer gets to answer that it closes the connection, too.
const CLOSE_TIMEOUT: Duration = Duration::from_secs(2);
/// Animated images arrive as base64, so leave room, but don't accept unlimited data.
const MAX_MESSAGE_SIZE: usize = 32 * 1024 * 1024;
/// If the owner falls behind this much, peers have to wait.
const INBOX_SIZE: usize = 256;

type Connection = u64;

enum Reply {
    Text(String),
    Close(CloseCode),
}

/// What the background has to report.
pub enum News {
    Connected(Connection, Peer),
    Text(Connection, String),
    Closed(Connection),
    /// Time to register is over.
    Late(Connection),
    /// Output of the plugin's run with this ID.
    Output(String, Vec<u8>),
    /// The run with this ID has ended.
    Finished(String, bool),
    /// Those of the watched apps that are running.
    Apps(BTreeSet<String>),
    /// The timer with this number, set for a plugin, ran out.
    Timer(String, u64),
}

pub struct Peer(UnboundedSender<Reply>);

/// The way into the inbox.
#[derive(Clone)]
pub struct Reporter {
    news: mpsc::Sender<News>,
    wake: Arc<Wake>,
}

impl Reporter {
    pub async fn report(&self, news: News) {
        if self.news.send(news).await.is_ok() {
            self.wake.set();
        }
    }

    /// For threads outside of the runtime.
    pub fn send_blocking(&self, news: News) {
        if self.news.blocking_send(news).is_ok() {
            self.wake.set();
        }
    }
}

pub struct Inbox {
    news: mpsc::Receiver<News>,
    wake: Arc<Wake>,
}

impl Inbox {
    pub fn new() -> io::Result<(Reporter, Self)> {
        let wake = Arc::new(Wake::new()?);
        let (sender, receiver) = mpsc::channel(INBOX_SIZE);
        Ok((Reporter { news: sender, wake: Arc::clone(&wake) }, Self { news: receiver, wake }))
    }

    /// Readable while there is something to take.
    pub fn descriptor(&self) -> i64 {
        self.wake.raw()
    }

    pub fn take(&mut self) -> Option<News> {
        self.wake.clear();
        let news = self.news.try_recv().ok()?;
        self.wake.set(); // there may be more
        Some(news)
    }
}

async fn serve(connection: Connection, stream: TcpStream, reporter: Reporter) {
    let deadline = Instant::now() + REGISTRATION_TIMEOUT;
    let config = WebSocketConfig::default().max_message_size(Some(MAX_MESSAGE_SIZE)).max_frame_size(Some(MAX_MESSAGE_SIZE));
    let _ = stream.set_nodelay(true); // only makes key presses a little slower
    let Ok(Ok(socket)) = timeout_at(deadline, tokio_tungstenite::accept_async_with_config(stream, Some(config))).await else {
        return;
    };
    let (sender, replies) = mpsc::unbounded_channel();
    reporter.report(News::Connected(connection, Peer(sender))).await;
    let late = async {
        sleep_until(deadline).await;
        reporter.report(News::Late(connection)).await;
        std::future::pending::<()>().await;
    };
    let (mut sink, mut stream) = socket.split();
    let receive = async {
        while let Some(Ok(message)) = stream.next().await {
            if let Message::Text(text) = message {
                reporter.report(News::Text(connection, text.as_str().to_owned())).await;
            }
        }
    };
    tokio::select! {
        () = receive => {}
        () = reply(&mut sink, replies) => {}
        () = late => {}
    }
    drop((sink, stream));
    reporter.report(News::Closed(connection)).await;
}

/// Returns some time after closing the connection, or if the peer is gone.
async fn reply<S>(sink: &mut S, mut replies: UnboundedReceiver<Reply>)
where
    S: SinkExt<Message> + Unpin,
{
    while let Some(reply) = replies.recv().await {
        let sent = match reply {
            Reply::Text(text) => sink.send(Message::text(text)).await,
            Reply::Close(code) => {
                let _ = timeout(CLOSE_TIMEOUT, sink.send(Message::Close(Some(CloseFrame { code, reason: "".into() })))).await;
                sleep(CLOSE_TIMEOUT).await;
                return;
            }
        };
        if sent.is_err() {
            return;
        }
    }
    // The owner has dropped the connection without closing it.
}

struct Expected {
    register_event: String,
    connection: Option<Connection>,
}

/// What a piece of news means for the owner.
#[derive(Debug, PartialEq)]
pub enum Happening {
    Registered(String),
    Received(String, Object),
    Closed(String),
}

pub struct Server {
    port: u16,
    expected: HashMap<String, Expected>,
    /// With the ID they registered as.
    connections: HashMap<Connection, (Peer, Option<String>)>,
}

impl Server {
    /// Starts to listen on a free port.
    pub fn new(runtime: &Runtime, reporter: Reporter) -> io::Result<Self> {
        let listener = runtime.block_on(TcpListener::bind(SocketAddr::from((Ipv4Addr::LOCALHOST, 0))))?;
        let port = listener.local_addr()?.port();
        runtime.spawn(async move {
            let mut connection = 0;
            loop {
                connection += 1;
                match listener.accept().await {
                    Ok((stream, _)) => {
                        tokio::spawn(serve(connection, stream, reporter.clone()));
                    }
                    // Such as too many open files; that may pass.
                    Err(_) => sleep(Duration::from_millis(100)).await,
                }
            }
        });
        Ok(Self { port, ..Self::closed() })
    }

    /// One that nobody can connect to.
    pub fn closed() -> Self {
        Self { port: 0, expected: HashMap::new(), connections: HashMap::new() }
    }

    pub fn port(&self) -> u16 {
        self.port
    }

    /// Allows one peer to register as @p id.
    pub fn expect(&mut self, id: &str, register_event: &str) {
        let connection = self.expected.get(id).and_then(|expected| expected.connection);
        self.expected.insert(id.to_owned(), Expected { register_event: register_event.to_owned(), connection });
    }

    /// Closes the peer's connection and forgets the ID.
    pub fn forget(&mut self, id: &str) {
        if let Some(connection) = self.expected.remove(id).and_then(|expected| expected.connection) {
            self.close(connection, CloseCode::Normal);
        }
    }

    fn close(&mut self, connection: Connection, code: CloseCode) {
        if let Some((peer, _)) = self.connections.remove(&connection) {
            let _ = peer.0.send(Reply::Close(code)); // fails if it is gone already
        }
    }

    pub fn is_registered(&self, id: &str) -> bool {
        self.expected.get(id).is_some_and(|expected| expected.connection.is_some())
    }

    /// Does nothing if the peer is not connected.
    pub fn send(&self, id: &str, message: &Value) {
        let connection = self.expected.get(id).and_then(|expected| expected.connection);
        if let Some((peer, _)) = connection.and_then(|connection| self.connections.get(&connection)) {
            let _ = peer.0.send(Reply::Text(message.to_string())); // the same
        }
    }

    /// Works through a piece of news from the inbox.
    pub fn handle(&mut self, news: News) -> Option<Happening> {
        match news {
            News::Connected(connection, peer) => {
                self.connections.insert(connection, (peer, None));
                None
            }
            News::Text(connection, text) => {
                let (_, id) = self.connections.get(&connection)?;
                let message = json::parse_object(text.as_bytes());
                match id {
                    None => self.register(connection, &message),
                    Some(id) if message.is_empty() => {
                        crate::warn(&format!("Ignoring a message that is not a JSON object from {id}"));
                        None
                    }
                    Some(id) => Some(Happening::Received(id.clone(), message)),
                }
            }
            News::Closed(connection) => {
                let (_, id) = self.connections.remove(&connection)?;
                let id = id?;
                self.expected.get_mut(&id)?.connection = None;
                Some(Happening::Closed(id))
            }
            News::Late(connection) => {
                if self.connections.get(&connection)?.1.is_none() {
                    self.close(connection, CloseCode::Policy);
                }
                None
            }
            News::Output(..) | News::Finished(..) | News::Timer(..) | News::Apps(..) => None,
        }
    }

    fn register(&mut self, connection: Connection, message: &Object) -> Option<Happening> {
        let id = message.string("uuid");
        let expected = self.expected.get_mut(&id).filter(|expected| expected.connection.is_none() && message.text("event") == Some(&expected.register_event));
        if let (Some(expected), Some((_, registered))) = (expected, self.connections.get_mut(&connection)) {
            expected.connection = Some(connection);
            *registered = Some(id.clone());
            return Some(Happening::Registered(id));
        }
        crate::warn("Rejecting a connection with an unknown registration");
        self.close(connection, CloseCode::Policy);
        None
    }
}

/// Everything in the background runs on one thread of its own.
pub fn runtime() -> io::Result<Runtime> {
    tokio::runtime::Builder::new_multi_thread().worker_threads(1).thread_name("plugins").enable_all().build()
}

#[cfg(test)]
mod tests {
    #![allow(clippy::unwrap_used)]
    use super::*;
    use tokio_tungstenite::{MaybeTlsStream, WebSocketStream, connect_async};

    type Client = WebSocketStream<MaybeTlsStream<TcpStream>>;

    struct Setup {
        runtime: Runtime,
        inbox: Inbox,
        server: Server,
    }

    impl Setup {
        fn new() -> Self {
            let runtime = runtime().unwrap();
            let (reporter, inbox) = Inbox::new().unwrap();
            let server = Server::new(&runtime, reporter).unwrap();
            Self { runtime, inbox, server }
        }

        fn connect(&self) -> Client {
            self.runtime.block_on(connect_async(format!("ws://127.0.0.1:{}", self.server.port()))).unwrap().0
        }

        fn say(&self, client: &mut Client, text: &str) {
            self.runtime.block_on(client.send(Message::text(text))).unwrap();
        }

        fn next(&mut self) -> Happening {
            let start = Instant::now();
            while start.elapsed() < Duration::from_secs(10) {
                match self.inbox.take() {
                    Some(news) => {
                        if let Some(happening) = self.server.handle(news) {
                            return happening;
                        }
                    }
                    None => std::thread::sleep(Duration::from_millis(1)),
                }
            }
            panic!("nothing happened");
        }

        /// Handles what comes until the server closes the connection, and returns why it did.
        fn closing(&mut self, client: &mut Client) -> (usize, Option<CloseCode>) {
            let mut messages = 0;
            loop {
                while let Some(news) = self.inbox.take() {
                    self.server.handle(news);
                }
                match self.runtime.block_on(async { timeout(Duration::from_millis(5), client.next()).await }) {
                    Ok(Some(Ok(Message::Close(frame)))) => return (messages, frame.map(|frame| frame.code)),
                    Ok(Some(Ok(_))) => messages += 1,
                    Ok(_) => return (messages, None),
                    Err(_) => {}
                }
            }
        }
    }

    const REGISTRATION: &str = r#"{"event":"hello","uuid":"a"}"#;

    #[test]
    fn hangs_up_on_the_silent() {
        let mut setup = Setup::new();
        let mut client = setup.connect();
        assert_eq!(setup.closing(&mut client), (0, Some(CloseCode::Policy)));
    }

    #[test]
    fn carries_large_messages() {
        let mut setup = Setup::new();
        setup.server.expect("a", "hello");
        let mut client = setup.connect();
        setup.say(&mut client, REGISTRATION);
        assert_eq!(setup.next(), Happening::Registered("a".into()));
        let image = "x".repeat(20 * 1024 * 1024);
        setup.say(&mut client, &serde_json::json!({"image": image}).to_string());
        assert!(matches!(setup.next(), Happening::Received(id, message) if id == "a" && message.text("image") == Some(&image)));
        let _ = setup.runtime.block_on(client.send(Message::text("x".repeat(MAX_MESSAGE_SIZE + 1)))); // cut off on the way
        assert_eq!(setup.next(), Happening::Closed("a".into()));
        // The ID stays valid, for a page that is loaded again.
        let mut client = setup.connect();
        setup.say(&mut client, REGISTRATION);
        assert_eq!(setup.next(), Happening::Registered("a".into()));
    }

    #[test]
    fn forgets_at_once_but_sends_the_rest() {
        let mut setup = Setup::new();
        setup.server.expect("a", "hello");
        let mut client = setup.connect();
        setup.say(&mut client, REGISTRATION);
        assert_eq!(setup.next(), Happening::Registered("a".into()));
        setup.say(&mut client, r#"{"event":"late"}"#);
        std::thread::sleep(Duration::from_millis(50)); // in the inbox by now
        for _ in 0..3 {
            setup.server.send("a", &serde_json::json!({}));
        }
        setup.server.forget("a");
        while let Some(news) = setup.inbox.take() {
            assert_eq!(setup.server.handle(news), None);
        }
        assert_eq!(setup.closing(&mut client), (3, Some(CloseCode::Normal)));
    }
}
