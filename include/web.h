/*
    web.h - Fast, secure, tiny web server for embedded applications

    The Web Server Module provides a high-performance, secure web server designed
    for embedded applications. Features include HTTP/1.0 and HTTP/1.1 support, TLS/SSL encryption,
    WebSocket support, SSE (Server-Sent Events), file upload/download capabilities, session management
    with XSRF protection, comprehensive input validation and sanitization, configurable request/response
    limits, flexible routing system, and the ability to invoke C functions bound to URL routes.

    The web server is designed for embedded IoT applications and integrates tightly with the
    Safe Runtime (r module) for memory management, fiber coroutines for concurrency, JSON5
    configuration parsing, cryptographic functions, and WebSocket protocol support.

    Key architectural features:
    - Single-threaded with fiber coroutines for concurrency
    - Null-tolerant APIs that gracefully handle NULL arguments
    - Cross-platform support (Linux, macOS, Windows/WSL, ESP32, FreeRTOS)
    - Modular design with minimal interdependencies
    - Professional HTML documentation generation via Doxygen

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

#ifndef _h_WEB
#define _h_WEB             1

/*
    ME_COM defaults -- must be before includes so dependent headers see them.
    r.h defines: ME_COM_R, ME_COM_OSDEP, ME_COM_UCTX, ME_COM_SSL, ME_COM_OPENSSL, ME_COM_MBEDTLS
    crypt.h defines: ME_COM_CRYPT
 */
#ifndef ME_NAME
    #define ME_NAME        "web"
#endif
#ifndef ME_TITLE
    #define ME_TITLE       ME_NAME
#endif
#ifndef ME_COM_WEB
    #define ME_COM_WEB     1
#endif
#ifndef ME_COM_JSON
    #define ME_COM_JSON    1
#endif
#ifndef ME_COM_URL
    #define ME_COM_URL     1
#endif
#ifndef ME_COM_WEBSOCK
    #define ME_COM_WEBSOCK 1
#endif

/********************************** Includes **********************************/

#include "r.h"
#include "json.h"
#include "crypt.h"
#include "websock.h"

#if ME_COM_WEB
/*********************************** Defines **********************************/

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @name Feature Control Macros
 * @description Compile-time feature configuration macros for the Web Server Module.
 *     These macros control which features are included in the build.
 * @{
 */
#ifndef ME_WEB_HTTP_AUTH
    #define ME_WEB_HTTP_AUTH ME_CRYPT_BCRYPT        /**< Enable HTTP Basic and Digest authentication protocols */
#endif
#if ME_WEB_HTTP_AUTH && !ME_CRYPT_BCRYPT
//  Stored passwords are bcrypt hashes, so there is no way to verify a credential without it
    #error "ME_WEB_HTTP_AUTH requires ME_CRYPT_BCRYPT. Set ME_CRYPT_BCRYPT=1 or ME_WEB_HTTP_AUTH=0."
#endif
#if ME_WEB_HTTP_AUTH
    #ifndef ME_WEB_AUTH_BASIC
        #define ME_WEB_AUTH_BASIC  1                /**< Enable HTTP Basic authentication */
    #endif
    #ifndef ME_WEB_AUTH_DIGEST
        #define ME_WEB_AUTH_DIGEST 1                /**< Enable HTTP Digest authentication */
    #endif
#endif
//  Bounds user records whether or not HTTP authentication is compiled: sessions and webAddUser use it too
#ifndef ME_WEB_MAX_AUTH
    #define ME_WEB_MAX_AUTH 256                     /**< Default maximum length for usernames and password hashes */
#endif
#ifndef ME_WEB_SESSIONS
    #define ME_WEB_SESSIONS 1                       /**< Enable session management support */
#endif
#ifndef ME_WEB_MAX_AUTH_CLIENTS
    #define ME_WEB_MAX_AUTH_CLIENTS 256             /**< Maximum client addresses tracked for authentication failures */
#endif
#ifndef ME_WEB_UPLOAD
    #define ME_WEB_UPLOAD   1                       /**< Enable file upload functionality */
#endif
/*
    Whether the file handler can serve PUT and DELETE. Mutations need descriptor-relative operations to resist
    symlink swaps. Without them, PUT and DELETE fail closed with 405.
 */
#ifndef ME_WEB_MUTATIONS
    #if ME_UNIX_LIKE && defined(O_NOFOLLOW) && defined(O_DIRECTORY) && defined(AT_SYMLINK_NOFOLLOW)
        #define ME_WEB_MUTATIONS    1               /**< File handler supports PUT and DELETE */
    #else
        #define ME_WEB_MUTATIONS    0
    #endif
#endif
#ifndef ME_HTTP_SENDFILE
    #define ME_HTTP_SENDFILE        ME_HAS_SENDFILE /**< Enable sendfile for zero-copy file transfers */
#endif
#ifndef ME_WEB_FIBER_BLOCKS
    #if ME_WIN_LIKE || ME_UNIX_LIKE
        #define ME_WEB_FIBER_BLOCKS 1               /**< Enable fiber exception blocks for handler crash recovery */
    #else
        #define ME_WEB_FIBER_BLOCKS 0
    #endif
#endif
#ifndef ME_WEB_USER
    #define ME_WEB_USER             "nobody"        /**< Account a root-started server drops to without web.user */
#endif
/*
    Enable unauthenticated test actions only in test builds, independently of ME_DEBUG.
 */
#ifndef ME_WEB_TEST_ACTIONS
    #define ME_WEB_TEST_ACTIONS     0               /**< Compile and register the /test action table */
#endif
/** @} */

/**
 * @name Web Server Constants
 * @description Core constants used throughout the Web Server Module.
 * @{
 */
#define WEB_MAX_SIG          160        /**< Maximum size of controller.method URL portion in API signatures */
#define WEB_REALM            "web"      /**< Authentication realm when neither web.auth.realm nor web.name is set */
#define WEB_MAX_COOKIE_SIZE  8192       /**< Maximum size of cookie header (security limit) */
#define WEB_MAX_SIG_DEPTH    16         /**< Maximum recursion depth for signature validation */
#define WEB_MAX_RANGES       16         /**< Maximum ranges honoured in one Range header; more and the header is ignored
                                         */
#define WEB_MAX_BOUNDARY     70         /**< Maximum multipart boundary token length, per RFC 2046 section 5.1.1 */

/**
    Route request-validation setting.
    @description A route with no "validate" key is validated whenever the request resolves to a
    signature, so enabling web.signatures is sufficient to validate the endpoints the signature file
    describes. Setting "validate: true" additionally makes web.signatures.strict refuse a request
    that resolves to no signature at all, which is only meaningful for a route whose endpoints are
    all described. Setting "validate: false" exempts the route.
 */
#define WEB_VALIDATE_OFF     0          /**< Route explicitly exempted from request validation */
#define WEB_VALIDATE_ON      1          /**< Route explicitly validated; a missing signature is strict-checked */
#define WEB_VALIDATE_DEFAULT (-1)       /**< Validate when the request resolves to a signature */
/** @} */

/**
 * @name Platform-Specific Buffer Sizing
 * @description Buffer size definitions that adapt to platform memory constraints.
 *     Constrained platforms (ESP32, FreeRTOS, VxWorks) use base ME_BUFSIZE.
 *     Desktop/server platforms use boosted sizes for performance.
 * @{
 */
#if ESP32 || FREERTOS || VXWORKS
    #define WEB_BUF_BOOST_2X  ME_BUFSIZE
    #define WEB_BUF_BOOST_4X  ME_BUFSIZE
    #define WEB_BUF_BOOST_16X ME_BUFSIZE
#else
    #define WEB_BUF_BOOST_2X  (ME_BUFSIZE * 2)
    #define WEB_BUF_BOOST_4X  (ME_BUFSIZE * 4)
    #define WEB_BUF_BOOST_16X (ME_BUFSIZE * 16)
#endif
/** @} */

/*
    Dependencies
 */
/**
 * @name Configuration Defaults
 * @description Default configuration values for the Web Server Module.
 * @{
 */
#ifndef ME_WEB_CONFIG
    #define ME_WEB_CONFIG      "web.json5"     /**< Default configuration file name */
#endif
#ifndef WEB_SESSION_COOKIE
    #define WEB_SESSION_COOKIE "-web-session-" /**< Default session cookie name */
#endif
/** @} */

/**
 * @name Session State Variables
 * @description Internal session variable names for storing authentication state.
 * @{
 */
#define WEB_SESSION_USERNAME "_:username:_"         /**< Session state username variable */
#define WEB_SESSION_ROLE     "_:role:_"             /**< Session state role variable */
#define WEB_SESSION_XSRF     "_:xsrf:_"             /**< Session state XSRF token variable */
/** @} */

/**
 * @name XSRF Protection
 * @description Cross-Site Request Forgery protection configuration.
 * @{
 */
#ifndef WEB_XSRF_HEADER
    #define WEB_XSRF_HEADER "X-XSRF-TOKEN" /**< CSRF token name in HTTP headers */
#endif
#ifndef WEB_XSRF_PARAM
    #define WEB_XSRF_PARAM  "-xsrf-"       /**< CSRF parameter in form fields */
#endif
/** @} */

#define WEB_UNLIMITED       MAXINT64       /**< Value indicating unlimited resource usage */

/**
 * @name HTTP Chunk Processing States
 * @description State flags for HTTP chunked transfer encoding processing.
 * @{
 */
#define WEB_CHUNK_START     1              /**< Expecting a chunk-size line */
#define WEB_CHUNK_DATA      2              /**< Reading chunk data */
#define WEB_CHUNK_END       3              /**< Expecting the CRLF that ends the chunk data */
#define WEB_CHUNK_TRAILER   4              /**< Last chunk seen, reading trailer fields to the empty line */
#define WEB_CHUNK_EOF       5              /**< End of the chunked body */
/** @} */

#define WEB_HEADERS         16             /**< Initial number of header slots to allocate */
/** @} */

/*
    Forward declare
 */

/**
    Embedded web server forward declarations
    @description The web server provides a fast, secure, tiny web server for embedded applications.
        It requires the use of fibers from the portable runtime for concurrency. The web server supports
        HTTP/1.0, HTTP/1.1, TLS/SSL, WebSockets, file uploads, session management, and comprehensive
        security features including input validation and XSRF protection.
    @stability Evolving
 */
struct Web;
struct WebAction;
struct WebHost;
struct WebRoute;
struct WebSession;
struct WebUpload;
struct WebUser;

#if ME_WEB_HTTP_AUTH && ME_WEB_AUTH_DIGEST
#ifndef WEB_DIGEST_USERS
    /**
        Once the digest nonce table (web.limits.digest) is half full, each user may hold at most
        1/WEB_DIGEST_USERS of it. An entry is held for web.timeouts.digest after a nonce's first use, so under
        load a client taking a fresh nonce per request is limited to limits.digest / WEB_DIGEST_USERS requests
        per timeouts.digest (100 per minute by default). Clients that reuse a nonce with an increasing nonce
        count are not limited.
     */
    #define WEB_DIGEST_USERS 10
#endif

/**
    Nonce tracking entry for replay protection
    @description Tracks nonce usage and nonce count (nc) values to prevent replay attacks.
        Each nonce can be used multiple times (for pipelined requests), but the nc value
        must strictly increment with each use.
    @stability Internal
 */
typedef struct WebNonceEntry {
    Ticks created;              /**< Time when nonce was created (for expiration) */
    uint64 lastNc;              /**< Highest nonce count (nc) accepted for this nonce */
    char *username;             /**< User that first used the nonce. Allocated with the entry */
} WebNonceEntry;
#endif

/**
    HTTP Range request representation
    @description Represents a single byte range from an HTTP Range request header.
        Ranges are stored as a linked list to support multi-range requests.
        Range offsets are stored as exclusive end positions (end = last_byte + 1).
    @see RFC 7233
    @stability Evolving
 */
typedef struct WebRange {
    int64 start;                /**< Start byte offset (inclusive, 0-based) */
    int64 end;                  /**< End byte offset (exclusive, end = last_byte + 1) */
    int64 len;                  /**< Range length in bytes (end - start) */
    struct WebRange *next;      /**< Next range in linked list for multi-range requests */
} WebRange;

/******************************************************************************/

/**
    WebAction callback procedure
    @description Callback function signature for action routines that handle HTTP requests.
        Action routines are C functions bound to URL prefixes and invoked when matching requests are received.
    @param web Web request object containing all request state and response capabilities
    @stability Evolving
 */
typedef void (*WebProc)(struct Web *web);

/**
    WebHook callback procedure
    @description Callback function signature for web server event hooks. Hooks are invoked at
        important points during request processing to allow custom request handling and monitoring.
    @param web Web request object
    @param event Event identifier (WEB_HOOK_CONNECT, WEB_HOOK_START, WEB_HOOK_RUN, etc.)
    @return Zero to continue normal processing, non-zero to override default behavior
    @stability Evolving
 */
typedef int (*WebHook)(struct Web *web, int event);

/**
    Action function bound to a URL prefix
    @description Structure defining an action that maps URL prefixes to C callback functions.
        Actions enable the web server to invoke specific C functions when requests match configured URL patterns.
    @stability Evolving
 */
typedef struct WebAction {
    char *role;                         /**< Role to invoke action */
    char *match;                        /**< Path prefix */
    WebProc fn;                         /**< Function to invoke */
} WebAction;

/**
    Routing object to match a request against a path prefix
    @description Route configuration that defines how incoming HTTP requests are processed.
        Routes specify URL patterns, HTTP methods, authentication requirements, validation rules,
        and processing directives for matching requests.
    @stability Evolving
 */
typedef struct WebRoute {
    cchar *match;                       /**< Matching URI path pattern */
    bool compressed : 1;                /**< Serve pre-compressed files (.gz, .br) */
    bool exact : 1;                     /**< Segment match (no trailing "/"): the path and its subtree */
    bool freeMatch : 1;                 /**< The match was rewritten to canonical form and is owned by the route */
    int validate;                       /**< Validate requests: WEB_VALIDATE_* */
    bool xsrf : 1;                      /**< Use XSRF tokens */
    RHash *methods;                     /**< HTTP methods verbs */
    cchar *handler;                     /**< Request handler (file, action) */
    cchar *role;                        /**< Required user role or ability */
#if ME_WEB_HTTP_AUTH
    cchar *authType;                    /**< Required authentication type: "basic" or "digest" */
    cchar *algorithm;                   /**< Digest algorithm override: "MD5" or "SHA-256" */
#endif
    cchar *redirect;                    /**< Redirection */
    cchar *trim;                        /**< Portion to trim from path */
    bool stream;                        /**< Stream request body */
    bool webSockets;                    /**< Route endpoints speak WebSocket: a GET handshake switches protocols */
    bool upload;                        /**< Accept multipart/form-data uploads (route opt-in) */
    bool crossSite;                     /**< Accept unsafe methods from pages of other sites (route opt-in) */

    //  Client-side cache control configuration (opt-in via configuration)
    int cacheMaxAge;                    /**< Client cache max-age in seconds (0 = no max-age) */
    cchar *cacheDirectives;             /**< Cache-Control directives string (e.g., "public, must-revalidate") */
    RHash *extensions;                  /**< File extensions to cache (NULL = match all) */
} WebRoute;

/**
    Site-wide URL redirection configuration
    @description Defines a URL redirection rule that automatically redirects requests from
        one URL path to another with a specified HTTP status code.
    @stability Evolving
 */
typedef struct WebRedirect {
    cchar *from;                        /**< Original URL path */
    cchar *to;                          /**< Target URL */
    int status;                         /**< Redirection HTTP status code */
} WebRedirect;

/**
    Initialize the web module
    @description Initialize the web module and its dependencies. This function must be called
        before using any other web module functions. It sets up internal data structures,
        initializes the TLS subsystem if enabled, and prepares the module for operation.
    @return Zero if successful, otherwise a negative error code
    @stability Evolving
 */
PUBLIC int webInit(void);

/**
    Terminate the web module
    @description Clean up and terminate the web module. This function should be called when
        the web module is no longer needed. It releases all allocated resources, closes any
        open connections, and performs cleanup operations.
    @stability Evolving
 */
PUBLIC void webTerm(void);

/************************************** User ***********************************/
/**
    Authenticated user structure
    @description Represents an authenticated user with their credentials, role, and computed abilities.
        Users are loaded from the configuration file and stored in the host's user database. Each user
        has a username, encrypted password, a single role, and a computed set of abilities inherited from
        the role hierarchy.
    @stability Evolving
 */
typedef struct WebUser {
    char *username;             /**< User name */
    char *password;             /**< Encrypted password hash: H(username:realm:password). NULL if none */
    char *role;                 /**< Single role name assigned to this user */
    RHash *abilities;           /**< Computed abilities hash expanded from role inheritance */
} WebUser;

/**
    Free a user structure
    @description Free a user structure and all associated resources.
    @param user WebUser structure to free
    @stability Internal
 */
PUBLIC void webFreeUser(WebUser *user);

/************************************* Host ***********************************/
/**
    Web host structure
    @description The web host defines a complete web server instance with its configuration,
        listeners, active connections, and runtime state. Multiple web hosts can be created to
        serve different virtual hosts or listening endpoints. The host contains all the routing rules,
        security settings, session management, and operational parameters for the web server.
    @stability Evolving
 */
typedef struct WebHost {
    RList *listeners;           /**< List of WebListen objects - listening endpoints for this host */
    RList *webs;                /**< List of active Web request objects currently being processed */
    Json *config;               /**< JSON5 configuration object containing all host settings */
    Json *signatures;           /**< API signatures for request/response validation */

    int flags;                  /**< Host control flags for debugging and operation modes */
    bool freeConfig : 1;        /**< True if config object was allocated and must be freed */
    bool httpOnly : 1;          /**< Default HttpOnly flag for session cookies */
    bool strictSignatures : 1;  /**< Enforce strict API signature compliance for validation */
#if ME_WEB_FIBER_BLOCKS
    bool fiberBlocks : 1;       /**< Enable fiber exception blocks for handler crash recovery */
#endif

    WebHook hook;               /**< Event notification callback function */
    RHash *users;               /**< Hash table of authenticated users and their credentials */
    RHash *sessions;            /**< Hash table of active client sessions indexed by session ID */
    RHash *methods;             /**< Supported HTTP method verbs (GET, POST, PUT, DELETE, etc.) */
    RHash *mimeTypes;           /**< MIME type mappings indexed by file extension */
    RList *actions;             /**< Ordered list of WebAction objects for URL-to-function bindings */
    RList *routes;              /**< Ordered list of WebRoute objects for request routing */
    RList *redirects;           /**< Ordered list of WebRedirect objects for URL redirections */
    REvent sessionEvent;        /**< Session timer event */
    int roles;                  /**< Base ID of roles in config */
    int headers;                /**< Base ID for headers in config */
    int corsOrigins;            /**< JSON id of web.cors.origins, or -1 for same-origin only */

    cchar *name;                /**< Host name for canonical redirects and URL generation */
    cchar *index;               /**< Default index file (e.g., "index.html") for directory requests */
    cchar *sameSite;            /**< SameSite cookie attribute ("strict", "lax", or "none") */
    int secureCookie;           /**< Secure cookie attribute: 0 auto (TLS socket), 1 always, -1 never */
    cchar *sessionCookie;       /**< Cookie name used for session state storage */
    char *docs;                 /**< Document root directory path for serving static files */
    char *canonicalDocs;        /**< Canonical (realpath) document root used for containment checks */
    char *ip;                   /**< Default IP address for redirects when host IP is indeterminate */
    bool foldCase : 1;          /**< The documents filesystem folds case, so route matching must too */

    //  Timeout configuration (in seconds)
    Ticks inactivityTimeout;    /**< Maximum inactivity before closing connection (ticks) */
    Ticks parseTimeout;         /**< Maximum time allowed for parsing HTTP request headers (ticks) */
    Ticks receiveTimeout;       /**< Maximum time to receive a buffered request body (ticks) */
    Ticks requestTimeout;       /**< Maximum time for complete request processing (ticks) */
    Ticks sessionTimeout;       /**< Maximum inactivity before a session expires (ticks) */
    Ticks sessionLifetime;      /**< Maximum age of a session regardless of activity (ticks) */
    int connections;            /**< Current count of active client connections */
    int idleConnections;        /**< Connections idle between keep-alive requests, holding no fiber */
    RHash *clientConnections;   /**< Admitted connections indexed by client key (webGetAddressKey) */
    int64 connSequence;         /**< Connection sequence number for per-host connection tracking */

    RHash *authFailures;        /**< Authentication failure counts indexed by client IP address */
    Ticks failurePeriod;        /**< Period over which authentication failures are counted (ticks) */
    int maxFailures;            /**< Authentication failures per client per period before refusing (0 for no limit) */
    Ticks overflowStart;        /**< When the failure table first evicted a live record in the current period */
    int overflowFailures;       /**< Failures of evicted records in that period, shared by every untracked address */

    //  Stored password format, used by application logins and HTTP authentication
    cchar *realm;               /**< Authentication realm (default: host name) */
    cchar *algorithm;           /**< Password hash and Digest algorithm: "MD5" or "SHA-256" */
    char *decoyPassword;        /**< Bcrypt hash webCheckPassword verifies to pad every check to the same cost */
    int64 decoyRounds;          /**< Bcrypt cost of decoyPassword: the highest of any stored user */

#if ME_WEB_HTTP_AUTH
    //  HTTP authentication configuration (Basic/Digest protocols)
    cchar *authType;            /**< Challenge type for webHttpAuthenticate when a route sets no authType (web.auth.authType, default "basic"). Does not enable HTTP auth: only a route with its own authType requires it */
    char *secret;               /**< Nonce MAC key: per-process random value joined with web.auth.secret */
    int digestTimeout;          /**< Digest nonce time-to-live (seconds) */
    bool requireTlsForBasic : 1;/**< Require TLS for Basic authentication */
    char *opaque;               /**< Digest opaque value emitted in challenges */
#if ME_WEB_AUTH_DIGEST
    char *dummyDigestPassword;  /**< Fixed hash-format password used to equalize Digest auth timing for an unknown
                                   username */
    bool trackNonces : 1;       /**< Enable nonce replay protection tracking (disable for testing/benchmarks) */
    RHash *nonces;              /**< Hash table tracking nonces for replay protection */
    RHash *nonceUsers;          /**< Count of tracked nonces per username */
    REvent nonceCleanupEvent;   /**< Timer event for cleaning up expired nonces */
#endif
#endif

#if ME_WEB_UPLOAD
    //  Upload configuration
    char *uploadDir;            /**< Owned directory path where uploaded files are temporarily stored */
    bool removeUploads : 1;     /**< Automatically remove uploaded files when request completes */
#endif

    uchar etagSalt[16];         /**< Random salt hashed into file ETags so they do not disclose inodes */
    int hosts;                  /**< JSON id of web.hosts, the accepted Host names, or -1 to accept any */
    int proxies;                /**< JSON id of web.proxies, trusted reverse proxy addresses, or -1 for none */
    RList *deny;                /**< Filename glob patterns never served, whatever the route */

    //  Security and resource limits
    int maxBuffer;              /**< Maximum response buffer size in bytes */
    int maxDigest;              /**< Maximum digest nonces for replay protection */
    int maxHeader;              /**< Maximum HTTP header size in bytes */
    int maxConnections;         /**< Maximum number of simultaneous connections */
    int maxClientConnections;   /**< Maximum simultaneous connections per client (0 for no limit) */
    int maxBody;                /**< Maximum HTTP request body size in bytes */
    int maxRequests;            /**< Maximum number of requests per keep-alive connection */
    int maxSessions;            /**< Maximum number of concurrent user sessions */
    int maxUserSessions;        /**< Maximum number of concurrent sessions logged in as one user */
    int maxUpload;              /**< Maximum file upload size in bytes */
    int maxUploads;             /**< Maximum number of files per upload request */
    int maxVars;                /**< Maximum number of request query and form variables */

#if ME_COM_WEBSOCK
    cchar *webSocketsProtocol;  /**< WebSocket application sub-protocol identifier */
    int webSocketsOrigins;      /**< JSON id of web.webSockets.origins, or -1 for same-origin only */
    int webSocketsMaxMessage;   /**< Maximum WebSocket message size in bytes */
    int webSocketsMaxFrame;     /**< Maximum WebSocket frame size in bytes */
    Ticks webSocketsPingPeriod; /**< WebSocket ping period in Ticks (web.webSockets.ping), 0 for none */
    bool webSocketsValidateUTF; /**< Validate UTF-8 encoding in WebSocket text frames */
    bool webSocketsEnable;      /**< Enable WebSocket protocol support */
#endif /* ME_COM_WEBSOCK */
} WebHost;

/**
    Add an action callback for a URL prefix
    @description Register a C function to be invoked for HTTP requests matching a specific URL prefix.
        The action function will be called for any request whose URL path starts with the specified prefix.
        Actions provide a simple way to bind C code directly to URL routes without complex routing configuration.
        The specified role, if provided, will be used for authorization checking before invoking the action.
    @param host Web host object that will own this action
    @param prefix URL path prefix to match (e.g., "/api/", "/admin")
    @param fn WebProc callback function to invoke for matching requests
    @param role Required user role for authorization, or NULL for no role requirement
    @stability Evolving
 */
PUBLIC void webAddAction(WebHost *host, cchar *prefix, WebProc fn, cchar *role);

/**
 * @name Debug Tracing Flags
 * @description Flags for webAllocHost() to control debug tracing output.
 *     These flags can be combined using bitwise OR to enable multiple trace types.
 * @{
 */
#define WEB_SHOW_NONE         0x1   /**< Trace nothing (disable all tracing) */
#define WEB_SHOW_REQ_BODY     0x2   /**< Trace HTTP request body content */
#define WEB_SHOW_REQ_HEADERS  0x4   /**< Trace HTTP request headers */
#define WEB_SHOW_RESP_BODY    0x8   /**< Trace HTTP response body content */
#define WEB_SHOW_RESP_HEADERS 0x10  /**< Trace HTTP response headers */
/** @} */

/**
    Allocate a new host object
    @description Create and initialize a new web host with the specified configuration.
        The host will be configured according to the provided JSON5 configuration object.
        After allocation, the host can be started with webStartHost() to begin accepting requests.
    @param config JSON5 configuration object containing host settings, or NULL for defaults
    @param flags Debug tracing flags. Combine WEB_SHOW_NONE, WEB_SHOW_REQ_BODY, WEB_SHOW_REQ_HEADERS,
        WEB_SHOW_RESP_BODY, WEB_SHOW_RESP_HEADERS to control request/response tracing
    @return Allocated WebHost object, or NULL on allocation failure
    @stability Evolving
 */
PUBLIC WebHost *webAllocHost(Json *config, int flags);

/**
    Free a host object
    @description Release all resources associated with a web host and deallocate the host object.
        This will close all active connections, free all sessions, and cleanup all allocated memory.
        The host should be stopped with webStopHost() before calling this function.
    @param host Web host object to free
    @stability Evolving
 */
PUBLIC void webFreeHost(WebHost *host);

/**
    Get the fiber limit for a web server configuration
    @description Each connection is served on a fiber held for the whole request, so the fiber limit,
        not web.limits.connections, bounds the number of connections serviced at once. If limits.fibers
        is unset or zero, the limit is web.limits.connections plus the reserve. An explicit
        limits.fibers is returned as given, and an error is logged if it is below that value.
        Pass the result to rSetFiberLimits.
    @param config JSON5 configuration object containing the limits.fibers and web.limits.connections
        properties
    @param reserve Number of fibers needed beyond the connection limit for the application's own fibers
    @return The maximum number of fibers
    @stability Evolving
 */
PUBLIC int webGetFiberLimit(Json *config, int reserve);

/**
    Get the web documents directory for a host
    @description Retrieve the document root directory path where static files are served from.
        This directory is configured via the web.documents property in the host configuration.
    @param host Web host object
    @return Document root directory path, or NULL if not configured
    @stability Evolving
 */

PUBLIC cchar *webGetDocs(WebHost *host);

/**
    Set the default IP address for the host
    @description Configure the default IP address to use in redirects and URL generation
        when the host's IP address cannot be determined from the listening socket or request headers.
    @param host Web host object
    @param ip Default IP address string (e.g., "192.168.1.100")
    @stability Evolving
 */
PUBLIC void webSetHostDefaultIP(WebHost *host, cchar *ip);

/**
    Start listening for requests on the host
    @description Begin accepting HTTP connections on all configured listening endpoints.
        This creates socket listeners based on the host configuration and starts the request
        processing loop. The function will block until webStopHost() is called.
    @pre Must only be called from a fiber
    @param host Web host object to start
    @return Zero if successful, otherwise a negative error code
    @stability Evolving
 */
PUBLIC int webStartHost(WebHost *host);

/**
    Stop listening for requests on the host
    @description Stop accepting new connections and gracefully shutdown all listening endpoints.
        Existing connections will be allowed to complete their current requests before being closed.
        This function will cause webStartHost() to return.
    @pre Must only be called from a fiber
    @param host Web host object to stop
    @stability Evolving
 */
PUBLIC void webStopHost(WebHost *host);

/************************************ Upload **********************************/
#if ME_WEB_UPLOAD || DOXYGEN
/**
    File upload structure
    @description Represents a single file uploaded via HTTP multipart/form-data.
        Contains metadata about the uploaded file including original filename, content type,
        and temporary storage location. Upload files are automatically cleaned up when
        the request completes unless explicitly preserved.
    @stability Evolving
 */
typedef struct WebUpload {
    char *filename;       /**< Temporary filename on server where uploaded content is stored */
    char *clientFilename; /**< Original filename as provided by the client */
    char *contentType;    /**< MIME content type of the uploaded file */
    char *name;           /**< Form field name associated with this upload */
    size_t size;          /**< Total size of uploaded file in bytes */
    int fd;               /**< File descriptor for the temporary upload file (internal use) */
} WebUpload;

/*
    Internal APIs
 */
PUBLIC int webInitUpload(struct Web *web);
PUBLIC void webFreeUpload(struct Web *web);
PUBLIC int webProcessUpload(struct Web *web);
#endif

/*************************************** Web **********************************/
/**
 * @name Web Hook Event Types
 * @description Event types passed to WebHook callback functions during request processing.
 *     These events allow custom handling at important points in the request lifecycle.
 * @{
 */
#define WEB_HOOK_CONNECT    1  /**< New socket connection established */
#define WEB_HOOK_DISCONNECT 2  /**< Socket connection being closed */
#define WEB_HOOK_START      3  /**< New HTTP request started */
#define WEB_HOOK_RUN        4  /**< Ready to run request or custom request processing */
#define WEB_HOOK_ACTION     5  /**< About to invoke an action callback */
#define WEB_HOOK_NOT_FOUND  6  /**< Requested document/resource not found */
#define WEB_HOOK_ERROR      7  /**< Request processing error occurred */
#define WEB_HOOK_EXCEPTION  8  /**< Exception occurred during request processing */
#define WEB_HOOK_CLOSE      9  /**< WebSocket connection being closed */
#define WEB_HOOK_END        10 /**< End of request processing */
/** @} */

typedef struct WebListen {
    RSocket *sock;             /**< Socket */
    char *endpoint;            /**< Endpoint definition */
    int port;                  /**< Listening port */
    WebHost *host;             /**< Host owning this listener */
} WebListen;

/**
    Web request object
    @description The main request/response object representing an individual HTTP transaction.
        Contains all request state, parsed headers and body, response buffers, and processing context.
        Each Web object handles one complete HTTP request/response cycle and provides the primary
        API for reading request data and generating responses.
    @stability Evolving
 */
typedef struct Web {
    char *error;                /**< Error message string for request processing errors */
    cchar *method;              /**< HTTP request method in uppercase (GET, POST, PUT, DELETE, etc.) */
    char *url;                  /**< Complete request URL including query string */
    char *path;                 /**< URL path portion without query string or fragment */

    RBuf *body;                 /**< Parsed request body data (POST/PUT content) */
    RBuf *rx;                   /**< Raw incoming data buffer for request parsing */
    // RBuf *trace;                /**< Packet trace buffer for debugging */
    RBuf *buffer;               /**< Response output buffer for efficient response generation */

    Offset chunkRemaining;      /**< Bytes remaining in current HTTP chunk */
    ssize rxFraming;            /**< Chunk-size, chunk delimiter and trailer bytes received */
    ssize rxDecoded;            /**< Body bytes at the front of rx with their chunk framing removed */
    ssize rxLen;                /**< Total expected request content length */
    Offset rxRemaining;         /**< Request body bytes remaining to be read */
    ssize headerSize;           /**< Size of the request headers and delimiter */
    ssize rxRead;               /**< Bytes read from the request including headers */
    ssize txLen;                /**< Response content length for Content-Length header */
    Offset txRemaining;         /**< Response body bytes remaining to be sent */
    ssize lastEventId;          /**< Last Server-Sent Events (SSE) event identifier */

    uint status : 16;           /**< Request response HTTP status code */
    uint chunked : 4;           /**< Receive transfer chunk encoding state */
    uint chunkedTx : 1;         /**< Response body is framed with chunked transfer encoding */
    uint authenticated : 1;     /**< User authenticated and roleId defined */
    uint authChecked : 1;       /**< Authentication has been checked */
    uint httpAuthenticated : 1; /**< HTTP Basic or Digest credentials verified for this request */
    uint bodyRead : 1;          /**< The request body has been read and parsed */
    uint buffering : 1;         /**< The response body is being buffered (see webBuffer) */
    uint freeing : 1;           /**< webFree is in progress: a nested call returns */
    uint close : 1;             /**< Should the connection be closed after the request completes */
    uint connUpgrade : 1;       /**< The request Connection header lists the upgrade option */
    uint exists : 1;            /**< Does the requested resource exist */
    uint finalized : 1;         /**< The response has been finalized */
    uint formBody : 1;          /**< Is the current request a POSTed form */
    uint http10 : 1;            /**< Is the current request a HTTP/1.0 request */
    uint idle : 1;              /**< Waiting for the next keep-alive request, reclaimable at the limit */
    uint jsonBody : 1;          /**< Is the current request a POSTed json request */
    uint moreBody : 1;          /**< More response body to trace */
    uint secure : 1;            /**< Has secure listening endpoint */
    uint timedOut : 1;          /**< A read deadline expired with a request in flight */
    uint trimmed : 1;           /**< The route trim prefix was removed from the path */
    uint upgraded : 1;          /**< Is the connection upgraded to a WebSocket */
    uint writingHeaders : 1;    /**< Are headers being created and written */
    uint wroteHeaders : 1;      /**< Have the response headers been written */

    uint del : 1;               /**< Is the current request a DELETE request */
    uint get : 1;               /**< Is the current request a GET request */
    uint head : 1;              /**< Is the current request a HEAD request */
    uint options : 1;           /**< Is the current request an OPTIONS request */
    uint post : 1;              /**< Is the current request a POST request */
    uint put : 1;               /**< Is the current request a PUT request */
    uint trace : 1;             /**< Is the current request a TRACE request */

    uint ifModified:1;          /**< If-Modified-Since header was present */
    uint ifUnmodified:1;        /**< If-Unmodified-Since header was present */
    uint ifMatchPresent:1;      /**< If-Match header was present */
    uint ifNoneMatch:1;         /**< If-None-Match header was present */
    uint ifRange:1;             /**< If-Range header was present */

    WebHost *host;              /**< Owning host object */
    char *sessionId;            /**< Session id, re-resolved on each webGetSession call */
    struct WebSession *session; /**< Session resolved by the last webGetSession call */
    WebRoute *route;            /**< Matching route for this request */
    WebRoute *policy;           /**< Route a trim rewrite reached. Its gates apply as well as route's */
    WebListen *listen;          /**< Listening endpoint */
    RFiber *fiber;              /**< Current fiber object may change between requests */

    Json *vars;                 /**< Parsed request body variables */
    Json *qvars;                /**< Parsed request query string variables */
    int numVars;                /**< Count of client-supplied variables in vars and qvars */
    RSocket *sock;

    Ticks connectionStarted;    /**< Time when the connection started */
    Ticks started;              /**< Time when the request started */
    Ticks deadline;             /**< Timeout deadline for when the next I/O must complete */

    RBuf *rxHeaders;            /**< Request received headers */
    RHash *txHeaders;           /**< Output headers */

    //  Parsed request
    cchar *contentType;         /**< Receive content type header value */
    cchar *contentDisposition;  /**< Receive content disposition header value */
    cchar *ext;                 /**< Request URL extension */
    cchar *mime;                /**< Request mime type based on the extension */
    cchar *origin;              /**< Request origin header */
    cchar *protocol;            /**< Request HTTP protocol. Set to HTTP/1.0 or HTTP/1.1 */
    cchar *scheme;              /**< Request HTTP protocol. Set to "http", "https", "ws", or "wss" */
    cchar *upgrade;             /**< Request upgrade to websockets */
    char *query;                /**< Request URL query portion */
    char *redirect;             /**< Response redirect location. Used to set the Location header */
    char *hash;                 /**< Always NULL: a request-target carrying a fragment is refused */
    char *securityToken;        /**< Request security token */

    //  Conditional requests (RFC 7232)
    time_t since;               /**< Value of If-Modified-Since header in seconds since epoch */
    time_t unmodifiedSince;     /**< Value of If-Unmodified-Since header in seconds since epoch */
    RList *etags;               /**< List of ETags from the If-None-Match header */
    RList *matchEtags;          /**< List of ETags from the If-Match header */
    RList *retiredSessions;     /**< Sessions this request removed or rotated, freed when the request ends */
    time_t ifRangeSince;        /**< Date from the If-Range header in seconds since epoch */
    char *ifMatch;              /**< ETag from If-Range header (for conditional range requests) */

    //  Range requests (RFC 7233)
    WebRange *ranges;           /**< Linked list of requested byte ranges from Range header */
    WebRange *currentRange;     /**< Current range being processed (for iteration) */
    char *rangeBoundary;        /**< MIME multipart boundary string for multi-range responses */
    char *rmime;                /**< Ranged request mime type based on the extension */

    //  Auth
    char *cookie;               /**< Request cookie string. Multiple cookies are joined and separated by ";" */
    char *username;             /**< Username (allocated) */
    char *role;                 /**< Authorized role. Always an allocated copy owned by this Web, as the session
                                     cache and user table may be freed while a request fiber is blocked. */
    int signature;              /**< Index into host->signatures for this request */
    int64 count;                /**< Keep-alive reuse counter. Origin zero and incremented by one after each request */
    int64 conn;                 /**< Web connection sequence */

    //  Authentication and authorization (always available for session-based auth)
    struct WebUser *user;       /**< Authenticated user object */

#if ME_WEB_HTTP_AUTH
    //  HTTP Basic/Digest authentication state
    char *authType;             /**< Auth type from Authorization header ("basic" or "digest") */
    char *authDetails;          /**< Auth details (after "Basic " or "Digest ") */
    char *password;             /**< Decoded password (Basic) or empty (Digest) */

#if ME_WEB_AUTH_DIGEST
    //  Digest authentication fields
    char *algorithm;            /**< Digest algorithm ("MD5" or "SHA-256") */
    char *realm;                /**< Digest realm */
    char *nonce;                /**< Server/client nonce */
    char *opaque;               /**< Opaque value */
    char *uri;                  /**< Digest URI */
    char *qop;                  /**< Quality of protection */
    char *nc;                   /**< Nonce count */
    char *cnonce;               /**< Client nonce */
    char *digestResponse;       /**< Client's digest response */
    char *digest;               /**< Server-computed digest for comparison */
    bool staleNonce : 1;        /**< The nonce has a valid MAC but has expired */
#endif /* ME_WEB_AUTH_DIGEST */
#endif /* ME_WEB_HTTP_AUTH */

    RHash *uploads;             /**< Uploaded files by part name, last wins, for lookup. NULL without uploads */
#if ME_WEB_UPLOAD
    RList *uploadList;          /**< Owns every WebUpload, including any a duplicate name displaced */             /**<
                                   Table of uploaded files for this request */
    char *uploadName;           /**< Name of the current uploading file */
    char *uploadContentType;    /**< Content type of the current uploading file */
    WebUpload *upload;          /**< Current uploading file */
    int numUploads;             /**< Count of uploaded files */
    size_t uploadSize;          /**< Total file bytes written by this request, bounded by web.limits.upload */
    size_t uploadFieldSize;     /**< Total multipart form-field bytes held in memory, bounded by web.limits.body */
    cchar *uploadDir;           /**< Directory to place uploaded files */
    char *boundary;             /**< Upload part delimiter: CRLF, "--" and the boundary */
    size_t boundaryLen;         /**< Length of the boundary */
#endif
    struct WebSocket *webSocket;/**< Web socket object. NULL without WebSocket support */
} Web;

/**
    Add a header to the request response
    @description Add a HTTP response header with a formatted value. The header will be sent
        to the client when the response headers are written. Multiple headers with the same
        name will be combined according to HTTP standards.
    @param web Web request object
    @param key HTTP header name (case-insensitive)
    @param fmt Printf-style format string for the header value
    @param ... Arguments for the format string
    @stability Evolving
 */
PUBLIC void webAddHeader(Web *web, cchar *key, cchar *fmt, ...) PRINTF_ATTRIBUTE(3, 4);

/**
    Add a static string header to the request response
    @description Add a HTTP response header using a static string value. This is a higher
        performance alternative to webAddHeader() when the header value is a compile-time
        constant or persistent string that does not need to be copied.
    @param web Web request object
    @param key HTTP header name (case-insensitive)
    @param value Static string value for the header (must be persistent)
    @stability Evolving
 */
PUBLIC void webAddHeaderStaticString(Web *web, cchar *key, cchar *value);

/**
    Add a dynamic string header to the request response
    @description Add a HTTP response header with a dynamically allocated string value.
        The web server takes ownership of the string and will free it automatically.
        Use this when you have an allocated string that can be transferred to the web server.
    @param web Web request object
    @param key HTTP header name (case-insensitive)
    @param value Dynamically allocated string value (ownership transfers to web server)
    @stability Prototype
 */
PUBLIC void webAddHeaderDynamicString(Web *web, cchar *key, char *value);

/**
    Add a request header field to the Vary response header
    @description Merge a field into the response's Vary header, adding it only if not already
        listed, so one Vary names every request header the response depends on. A shared cache
        keys stored responses on these fields.
    @param web Web request object
    @param field Request header field name, such as "Accept-Encoding" or "Cookie"
    @stability Evolving
 */
PUBLIC void webAddVary(Web *web, cchar *field);

/**
    Add an Access-Control-Allow-Origin response header
    @description Add a CORS (Cross-Origin Resource Sharing) Access-Control-Allow-Origin header and
        add Origin to the Vary header. The request Origin is echoed only if it is the same origin as
        the request or is listed in the "web.cors.origins" configuration array. Otherwise the header
        names this host, so a browser refuses the cross-origin read. Listing "*" allows every origin
        to read the response and should only be used for public, unauthenticated data. No
        Access-Control-Allow-Credentials header is emitted.
    @param web Web request object
    @stability Evolving
 */
PUBLIC void webAddAccessControlHeader(Web *web);

/**
    Test whether the request Origin is allowed
    @description A request without an Origin header is allowed. Otherwise the origin must match an
        entry in the configuration array identified by originsId ("*" matches any origin) or, when
        originsId is negative, the scheme and Host of the request.
    @param web Web request object
    @param originsId JSON node id of a configured array of origins, or -1 for same-origin only
    @return True if the origin is allowed
    @stability Evolving
 */
PUBLIC bool webMatchOrigin(Web *web, int originsId);

/**
    Buffer the response body
    @description Enable response buffering to improve performance and allow automatic
        Content-Length header generation. All subsequent webWrite() calls will accumulate
        data in the buffer instead of sending immediately. When webFinalize() is called,
        the complete response will be sent with proper Content-Length header.
    @param web Web request object
    @param size Initial buffer size in bytes (will grow automatically if needed)
    @stability Evolving
 */
PUBLIC void webBuffer(Web *web, size_t size);

/**
    Read data and buffer until a given pattern or limit is reached
    @description Read data from the request stream into an internal buffer until a specific
        pattern is found or a byte limit is reached. The data remains in the buffer for
        subsequent processing and is not consumed by this call. If the pattern is not found
        before the limit, the buffer will contain the data read up to the limit. Only request
        body data is scanned: chunk framing is removed as the data arrives and a body of known
        length is never scanned past its end.
    @param web Web request object
    @param until Pattern string to search for
    @param limit Maximum number of bytes to buffer
    @return Number of bytes buffered up to and including the pattern, 0 if the pattern is not
        found before the limit, negative if the body ends before the pattern is seen or on errors
    @stability Evolving
 */
PUBLIC ssize webBufferUntil(Web *web, cchar *until, size_t limit);

/**
    Respond to the request with an error
    @description Generate a complete HTTP error response with the specified status code and message.
        This function sets the response status, adds appropriate headers, writes the error message
        as the response body, and finalizes the response. Use this only when a valid HTTP error
        response can be generated. Use webNetError() when the HTTP connection is compromised.
    @param web Web request object
    @param status HTTP response status code (e.g., 400, 404, 500)
        If the status is <= 0, the socket will be closed after the response is sent.
    @param fmt Printf-style format string for the error message body
    @param ... Arguments for the format string
    @return Zero if successful, negative on failure
    @stability Evolving
 */
PUBLIC int webError(Web *web, int status, cchar *fmt, ...) PRINTF_ATTRIBUTE(3, 4);

/**
    Log a refused authentication
    @description Writes one "info" message under the "auth" source:
        "Refused METHOD from IP on connection N: REASON (route 'MATCH')". The username, password,
        Authorization header and cookies are never logged. The server calls this when a request that
        presented credentials or a session cookie is refused by a route. Application login handlers call it
        for each failed login, with the same reason whatever the cause, so the log does not reveal which
        usernames exist.
    @param web Web request object
    @param reason Short description of the refusal
    @stability Evolving
 */
PUBLIC void webLogAuthFailure(Web *web, cchar *reason);

/**
    Extend the request timeout
    @description Extend the timeout values for a long-running request. Request duration is
        bounded by the configured request and inactivity timeout limits. This function allows
        extending both timeouts for the current request.
    @param web Web request object
    @param timeout Timeout value in milliseconds for both request and inactivity timeouts
    @stability DEPRECATED: Use webUpdateDeadline() instead
 */
PUBLIC void webExtendTimeout(Web *web, Ticks timeout);

/**
    Finalize response output
    @description Complete the HTTP response by writing any pending headers and finalizing
        the response body. This function MUST be called after all response content has been
        written. It ensures proper HTTP protocol compliance including Content-Length headers
        and transfer-encoding termination. The call is idempotent and safe to call multiple times.
    @param web Web request object
    @return Number of bytes written during finalization
    @stability Evolving
 */
PUBLIC ssize webFinalize(Web *web);

/**
    Get a request cookie value
    @description Extract a specific cookie value from the request Cookie header.
        Parses the Cookie header and returns the value for the named cookie.
    @param web Web request object
    @param name Cookie name to look up
    @return Allocated cookie value string, or NULL if not found. Caller must free.
    @stability Prototype
 */
PUBLIC char *webGetCookie(Web *web, cchar *name);

/**
    Get a request header value
    @description Retrieve the value of a specific HTTP request header. Header name
        matching is case-insensitive per HTTP standards.
    @param web Web request object
    @param key HTTP header name (case-insensitive)
    @return Header value string, or NULL if header not found
    @stability Evolving
 */
PUBLIC cchar *webGetHeader(Web *web, cchar *key);

/**
    Get the next request header in sequence
    @description Iterate through all HTTP request headers. Call repeatedly to enumerate
        all headers in the request. Set *pkey to NULL initially to start iteration.
    @param web Web request object
    @param pkey Pointer to header name pointer (input/output for iteration state)
    @param pvalue Pointer to receive header value pointer
    @return True if a header was returned, false when iteration is complete
    @stability Evolving
 */
PUBLIC bool webGetNextHeader(Web *web, cchar **pkey, cchar **pvalue);

/**
    Get the host name of the endpoint serving the request
    @description Determine the host name for the current request. Returns the configured
        WebHost name if available, otherwise uses the listening endpoint address, or
        falls back to the socket IP address. An IPv6 socket address is bracketed and carries no zone
        identifier. No response is generated on failure.
    @param web Web request object
    @return Newly allocated string containing the host name. Caller must free. Returns NULL if the
        socket address is unavailable, such as when the connection has closed.
    @stability Evolving
 */
PUBLIC char *webGetHostName(Web *web);

/**
    Get the authenticated user's role
    @description Retrieve the role of the currently authenticated user. The role is established
        during authentication and stored in the session state. Returns NULL if no user is
        authenticated or no role is assigned.
    @param web Web request object
    @return User's role string, or NULL if not authenticated. Reference is not long-term stable.
    @stability Evolving
 */
PUBLIC cchar *webGetRole(Web *web);

/**
    Get a request variable value from the request form/body
    @description Retrieve a form variable from the parsed request body
        Variables are parsed from URL-encoded form data (POST).
        JSON request bodies are also parsed and made available as variables.
    @param web Web request object
    @param name Variable name to look up
    @param defaultValue Default value to return if variable is not defined
    @return Variable value string, or defaultValue if not found
    @stability Evolving
 */
PUBLIC cchar *webGetVar(Web *web, cchar *name, cchar *defaultValue);

/**
    Get a request variable value from the request URI query
    @description Retrieve a form variable from the parsed request query string.
        Variables are parsed from URL-encoded or query parameters (GET).
    @param web Web request object
    @param name Variable name to look up
    @param defaultValue Default value to return if variable is not defined
    @return Variable value string, or defaultValue if not found
    @stability Evolving
 */
PUBLIC cchar *webGetQueryVar(Web *web, cchar *name, cchar *defaultValue);

/**
    Close the current request and issue no response
    @description Immediately close the connection without sending any HTTP response.
        Use this when the connection or request is compromised or the client cannot be trusted.
        No valid HTTP response is issued. The error message is logged for debugging purposes.
    @param web Web request object
    @param msg Printf-style error message for logging
    @param ... Arguments for the error message format string
    @return Zero if successful
    @stability Evolving
 */
PUBLIC int webNetError(Web *web, cchar *msg, ...) PRINTF_ATTRIBUTE(2, 3);

/**
    Parse a cookie header string and return a cookie value
    @description Parse the HTTP Cookie header and extract the value for a specific cookie.
        This is a lower-level function; consider using webGetCookie() for most use cases.
    @param web Web request object
    @param name Cookie name to extract
    @return Allocated cookie value string, or NULL if not found. Caller must free.
    @stability Evolving
 */
PUBLIC char *webParseCookie(Web *web, cchar *name);

/**
    Parse a URL into its components
    @description The url is parsed into components that are returned via
        the argument references. If a component is not present in the url, the
        reference will be set to NULL.
    @param url Web object
    @param scheme Pointer to scheme portion
    @param host Pointer to host portion
    @param port Pointer to port portion (a string)
    @param path Pointer to path portion
    @param query Pointer to query portion
    @param hash Pointer to hash portion
    @return An allocated storage buffer. Caller must free.
    @stability Evolving
 */
PUBLIC char *webParseUrl(cchar *url,
                         cchar **scheme,
                         cchar **host,
                         int *port,
                         cchar **path,
                         cchar **query,
                         cchar **hash);

/**
    Read request body data
    @description Read data from the HTTP request body into the provided buffer. This function
        handles chunked transfer encoding and content length limits automatically. The function
        will yield the current fiber if data is not immediately available, allowing other
        fibers to continue execution.
    @pre Must only be called from a fiber
    @param web Web request object
    @param buf Buffer to receive the request body data
    @param bufsize Maximum number of bytes to read
    @return Number of bytes read, 0 when all body data consumed, or negative on error
    @stability Evolving
 */
PUBLIC ssize webRead(Web *web, char *buf, size_t bufsize);

/**
    Read request body data directly from the rx buffer (zero-copy).
    @description Fills buffer and sets *dataPtr to the data location. Consumes data internally.
        Handles both regular Content-Length and chunked transfer encoding.
        This is more efficient than webRead for cases where the data can be processed directly
        from the buffer (e.g., writing to a file) without needing an intermediate copy.
    @pre Must only be called from a fiber.
    @param web Web request object.
    @param dataPtr Pointer to receive the data buffer address.
    @param desiredSize Desired number of bytes to make available.
    @return Number of bytes available in *dataPtr, 0 on EOF, or negative on error.
    @stability Internal
    @code
    char *ptr;
    ssize nbytes;
    while ((nbytes = webReadDirect(web, &ptr, ME_BUFSIZE * 4)) > 0) {
        write(fd, ptr, nbytes);
    }
    @endcode
 */
PUBLIC ssize webReadDirect(Web *web, char **dataPtr, size_t desiredSize);

/**
    Read request body data until a given pattern is reached.
    @description This routine will read the body data and return the number of bytes read.
        This routine will block the current fiber if necessary. Other fibers continue to run.
    @pre Must only be called from a fiber.
    @param web Web object
    @param until Pattern to read until. Set to NULL for no pattern.
    @param buf Data buffer to read into
    @param bufsize Size of the buffer
    @return The number of bytes read. Return < 0 for errors and 0 when all the body data has been read.
    @stability Internal
 */
PUBLIC ssize webReadUntil(Web *web, cchar *until, char *buf, size_t bufsize);

/**
    Redirect the client to a new URL
    @description Send an HTTP redirect response to the client. Sets the Location header
        and appropriate status code to instruct the client to request a different URL. When web.name
        is not set, a target with no scheme, host or port ("/path", "?query") is sent as a relative
        reference, so the client keeps the scheme, host and port it used, including behind a proxy.
        Otherwise a target without a host is completed with web.name, the listen endpoint or the
        socket address.
    @pre Must only be called from a fiber
    @param web Web request object
    @param status HTTP redirect status code (301 for permanent, 302 for temporary)
    @param uri Target URL for the redirect
    @stability Evolving
 */
PUBLIC void webRedirect(Web *web, int status, cchar *uri);

/**
    Redirect the client to a path on this server
    @description Send an HTTP redirect whose Location is the given relative reference (RFC 9110
        10.2.2). The client resolves it against the URL it requested, so the target keeps the scheme,
        host and port the client used, whatever proxy sits in front of this server. Prefer this to
        webRedirect for same-origin redirects: for a target naming a scheme or port, webRedirect builds
        an absolute URL from this server's own view of its scheme and address.
    @pre Must only be called from a fiber
    @param web Web request object
    @param status HTTP redirect status code (301 for permanent, 302 for temporary)
    @param path Absolute path beginning with a single "/", with optional query and fragment
    @stability Evolving
 */
PUBLIC void webRedirectLocal(Web *web, int status, cchar *path);

/**
    Remove a request variable
    @description Remove a variable from the request's variable collection. This affects
        variables parsed from form data, query strings, or programmatically set variables.
    @param web Web request object
    @param name Variable name to remove
    @stability Evolving
 */
PUBLIC void webRemoveVar(Web *web, cchar *name);

/**
    Write a file response
    @description Read from an open file descriptor and send it as the HTTP response body.
        Supports sending a portion of the file by specifying offset and length.
        Uses zero-copy sendfile on non-TLS connections when available.
        The function will yield the current fiber as needed to avoid blocking other
        concurrent operations.
    @pre Must only be called from a fiber
    @param web Web request object
    @param fd Open file descriptor to read from (file or pipe)
    @param offset Byte offset in the file to start reading from
    @param len Number of bytes to send from the file
    @return Number of bytes written to the response, or negative on error
    @stability Evolving
 */
PUBLIC ssize webSendFile(Web *web, int fd, Offset offset, ssize len);

/**
    Set the content length for the response
    @description Set the HTTP Content-Length header value for the response. This should be
        called before writing the response body if the total size is known in advance.
        Setting content length enables HTTP keep-alive connections.
    @param web Web request object
    @param len Response body length in bytes
    @stability Evolving
 */
PUBLIC void webSetContentLength(Web *web, size_t len);

/**
    Set the response HTTP status code
    @description Set the HTTP status code for the response (e.g., 200, 404, 500).
        This must be called before writing response headers or body content.
    @param web Web request object
    @param status HTTP status code (e.g., 200 for OK, 404 for Not Found)
    @stability Evolving
 */
PUBLIC void webSetStatus(Web *web, int status);

/**
    Set a request variable value
    @description Add or update a request variable in the web object's variable collection.
        Request variables are typically parsed from form data or query strings, but can
        be programmatically set using this function.
    @param web Web request object
    @param name Variable name
    @param value Variable value to set
    @stability Evolving
 */
PUBLIC void webSetVar(Web *web, cchar *name, cchar *value);



/**
    Validate a request body and query with the API signature.
    The API signature is selected from the request URL before this routine is called.
    This routine will generate an error response if the signature is not found and strictSignatures is true.
    @param web Web object
    @return True if the request is valid. Otherwise, return false and generate an error response to the client..
    @stability Internal
 */
PUBLIC bool webValidateRequest(Web *web);

/**
    Low level routine to validate a string body against a signature
    @description Use this routine to validate request and response bodies if you cannot use the
        integrated validation or webValidateRequestBody.
    @param web Web object
    @param buf Optional buffer to store the validated data.
    @param data Request body data
    @param sigKey Signature key to validate against. Set to NULL for the standard response signature.
    @param tag Tag name for the request body. Set to "request", "response" or "query".
    @return True if the request is valid. Otherwise, return false and generate an error response to the client.
    @stability Evolving
 */
PUBLIC bool webValidateData(Web *web, RBuf *buf, cchar *data, cchar *sigKey, cchar *tag);

/**
    Validate a JSON object against the API signature.
    @description Use this routine to validate request and response bodies if you cannot use the
        integrated validation or webValidateRequestBody.
    @param web Web object
    @param buf Optional buffer to store the validated JSON.
    @param cjson JSON object
    @param jid Base JSON node ID from which to convert. Set to zero for the top level. If NULL, the top level is used.
    @param sigKey Signature key to validate against. Set to NULL for the standard response signature.
    @param tag Tag name for the request body. Set to "request", "response" or "query".
    @return True if the request is valid. Otherwise, return false and generate an error response to the client.
    @stability Evolving
 */
PUBLIC bool webValidateJson(Web *web, RBuf *buf, const Json *cjson, int jid, cchar *sigKey, cchar *tag);

/**
    Validate a JSON object against the API signature and write the validated JSON to a buffer.
    @param web Web object
    @param buf Optional buffer to store the validated JSON.
    @param cjson JSON object
    @param jid Base JSON node ID from which to convert. Set to zero for the top level. If NULL, the top level is used.
    @param sid Signature ID to validate against.
    @param depth Depth of the JSON object.
    @param tag Tag name for the request body. Set to "request", "response" or "query".
    @return True if the request is valid. Otherwise, return false and generate an error response to the client.
    @stability Evolving
 */
PUBLIC bool webValidateSignature(Web *web, RBuf *buf, const Json *cjson, int jid, int sid, int depth, cchar *tag);

/**
    Write response data
    @description Write data to the HTTP response body. This function automatically writes
        response headers if they haven't been sent yet. The function will yield the current
        fiber if the socket buffer is full, allowing other fibers to continue execution.
        This function does NOT call webFinalize(). You must call webFinalize() after all
        response content has been written to complete the request.
    @pre Must only be called from a fiber
    @param web Web request object
    @param buf Buffer containing data to write
    @param bufsize Number of bytes to write
    @return Number of bytes written, or negative on error
    @stability Evolving
 */
PUBLIC ssize webWrite(Web *web, cvoid *buf, size_t bufsize);

/**
    Write formatted string response data
    @description Write a formatted string to the HTTP response body using printf-style
        formatting. This is a convenience function that formats the string and calls webWrite().
        The function will yield the current fiber if necessary.
        This function does NOT call webFinalize(). You must call webFinalize() after all
        response content has been written to complete the request.
    @pre Must only be called from a fiber
    @param web Web request object
    @param fmt Printf-style format string
    @param ... Arguments for the format string
    @return Number of bytes written, or negative on error
    @stability Evolving
 */
PUBLIC ssize webWriteFmt(Web *web, cchar *fmt, ...) PRINTF_ATTRIBUTE(2, 3);

/**
    Write JSON object as response data
    @description Serialize a JSON object and write it to the HTTP response body.
        Automatically sets the Content-Type header to "application/json" if not already set.
        The function will yield the current fiber if necessary.
        This function does NOT call webFinalize(). You must call webFinalize() after all
        response content has been written to complete the request.
    @pre Must only be called from a fiber
    @param web Web request object
    @param json JSON object to serialize and send
    @return Number of bytes written, or negative on error
    @stability Evolving
 */
PUBLIC ssize webWriteJson(Web *web, const Json *json);

/**
    Write request response headers
    @description This will write the HTTP response headers. This writes the supplied headers and any required headers if
       not supplied.
        This routine will block the current fiber if necessary. Other fibers continue to run.
        This function does NOT call webFinalize(). You must call webFinalize() after all
        response content has been written to complete the request.
    @pre Must only be called from a fiber.
    @param web Web object
    @return The number of bytes written.
    @stability Evolving
 */
PUBLIC ssize webWriteHeaders(Web *web);

/**
    Write a response using a static string
    @description This routine writes a single plain text response using a static string and
        finalizes the response in one call. This is a higher performance alternative to
        webWriteResponse() when the message is a compile-time constant or persistent string
        that does not need printf-style formatting.
        If status is zero, set the status to 400 and close the socket after issuing the response.
        It will block the current fiber if necessary. Other fibers continue to run.
        This will set the Content-Type header to text/plain.
    @pre Must only be called from a fiber.
    @param web Web object
    @param status HTTP status code. If the status is less than or equal to zero, close the socket after issuing the
       response. If status is zero, default the status to 400.
    @param msg Static message string (must be persistent, will not be copied or freed)
    @return The number of bytes written.
    @stability Evolving
 */
PUBLIC ssize webWriteResponseString(Web *web, int status, cchar *msg);

/**
    Write a response with printf-style formatting
    @description This routine writes a single plain text response and finalizes the
        response in one call.  If status is zero, set the status to 400 and close the
        socket after issuing the response.  It will block the current fiber if necessary.
        Other fibers continue to run. This will set the Content-Type header to text/plain.
    @pre Must only be called from a fiber.
    @param web Web object
    @param status HTTP status code. If the status is less than or equal to zero, close the socket after issuing the
       response. If status is zero, default the status to 400.
    @param fmt Printf style message string
    @param ... Format arguments.
    @return The number of bytes written.
    @stability Evolving
 */
PUBLIC ssize webWriteResponse(Web *web, int status, cchar *fmt, ...) PRINTF_ATTRIBUTE(3, 4);

/**
    Write an SSE event to the client
    @description Write a Server-Sent Events (SSE) event to the client. This function does NOT
        call webFinalize(). For SSE streams, you typically do not call webFinalize() until
        the stream is complete. For regular responses, you must call webFinalize() after all
        response content has been written to complete the request.
        Line breaks (CR, LF or CRLF) in the formatted data are sent as separate data fields,
        which the client rejoins with newlines.
    @param web Web object
    @param id Event ID
    @param name Event name. Must not contain CR or LF.
    @param fmt Printf style message string
    @param ... Format arguments.
    @return The number of bytes written, or a negative error code. R_ERR_BAD_ARGS if the name
        contains a line break.
    @stability Evolving
 */
PUBLIC ssize webWriteEvent(Web *web, int64 id, cchar *name, cchar *fmt, ...) PRINTF_ATTRIBUTE(4, 5);

/**
    Write response data from a JSON object and validate against the API signature
    This routine will block the current fiber if necessary. Other fibers continue to run.
    This function does NOT call webFinalize(). You must call webFinalize() after all
    response content has been written to complete the request.
    @pre Must only be called from a fiber.
    @param web Web object
    @param json JSON object
    @param sigKey Signature key to validate against. Set to NULL for the standard response signature.
    @return The number of bytes written, or -1 for errors.
    @stability Evolving
 */
PUBLIC ssize webWriteValidatedJson(Web *web, const Json *json, cchar *sigKey);

/**
    Write a buffer with a validated signature
    @description Write response data from a buffer and validate against the API signature.
        This function does NOT call webFinalize(). You must call webFinalize() after all
        response content has been written to complete the request.
    @pre Must only be called from a fiber.
    @param web Web object
    @param buf Buffer of data to write.
    @param sigKey Signature key to validate against. Set to NULL for the standard response signature.
    @return The number of bytes written.
    @stability Evolving
 */
PUBLIC ssize webWriteValidatedData(Web *web, cchar *buf, cchar *sigKey);

/*
    Internal APIs
 */
PUBLIC void webAddStandardHeaders(Web *web);
PUBLIC int webAlloc(WebListen *listen, RSocket *sock);
PUBLIC bool webCheckSignature(Web *web, Json *json, int nid, JsonNode *signature, int depth);
PUBLIC size_t webBufferedBody(Web *web);
PUBLIC void webConsumeBody(Web *web, size_t nbytes);
PUBLIC int webConsumeInput(Web *web);
PUBLIC int webFileHandler(Web *web);
PUBLIC void webFree(Web *web);
PUBLIC void webFreeIdle(Web *web);
PUBLIC void webFreeRanges(Web *web);
PUBLIC void webClose(Web *web);
PUBLIC int webAddRequestVar(Web *web, Json *vars, cchar *name, cchar *value);
PUBLIC int webParseForm(Web *web);
PUBLIC int webParseQuery(Web *web);
PUBLIC int webParseEncoded(Web *web, Json *vars, cchar *str);
PUBLIC Json *webParseJson(Web *web);
PUBLIC bool webParseHeadersBlock(Web *web, char *headers, size_t headersSize, bool upload);
PUBLIC int webReadBody(Web *web);
PUBLIC void webSetCacheControlHeaders(Web *web);
PUBLIC void webTestInit(WebHost *host, cchar *prefix);
PUBLIC void webUpdateDeadline(Web *web);
PUBLIC int webValidateUrl(Web *web);

/************************************ Session *********************************/
/**
 * @name Cookie Configuration Flags
 * @description Flags for webSetCookie() to override default cookie settings.
 *     Use WEB_COOKIE_OVERRIDE combined with other flags to customize cookie behavior.
 * @{
 */
#define WEB_COOKIE_OVERRIDE  0x1           /**< Override the default cookie settings from host config */
#define WEB_COOKIE_HTTP_ONLY 0x2           /**< Set the HttpOnly flag (prevent JavaScript access) */
#define WEB_COOKIE_SECURE    0x4           /**< Set the Secure flag (HTTPS only) */
#define WEB_COOKIE_SAME_SITE 0x8           /**< SameSite always comes from web.sessions.sameSite (compatibility) */
/** @} */

typedef struct WebSession {
    char *id;                              /**< Session ID key */
    Ticks lifespan;                        /**< Session inactivity timeout (ticks) */
    Ticks created;                         /**< When the session was created */
    Ticks expires;                         /**< When the session expires: idle or lifetime, whichever is first */
    RHash *cache;                          /**< Cache of session variables */
    char *client;                          /**< Client key (webGetClientKey) of the request that created it */
} WebSession;

/**
    Add the security token to the response.
    @description To minimize form replay attacks, an XSRF security token can be utilized for requests on a route.
    This call will set an XSRF security token in the response as a response header and as a response cookie.
    Client-side Javascript can then send this token as a request header in subsquent POST requests.
    This will be caused automatically by the server for GET requests on a route with the 'xsrf' flag set to true.
    You can call this API for other requests to ensure a security token is present.
    To configure the server to require security tokens, set xsrf to true in the route.
    @param web Web object
    @param recreate Set to true to recreate the security token.
    @stability Prototype
 */
PUBLIC int webAddSecurityToken(Web *web, bool recreate);

/**
    Check an XSRF security token.
    @description Check the request security token against the security token defined in the session state. This function
       is called automatically by the web framework for state-changing requests on routes with the 'xsrf' flag set to
       true. You should not need to call it directly.  Make sure you have
    the 'Access-Control-Expose-Headers': 'X-XSRF-TOKEN' header set in your web.json5 headers configuration so the client
       can access the token.
    If the token is invalid, the request will be rejected with a 400 status code.
    @param web Web object
    @return True if the security token matches the session held token.
    @stability Prototype
 */
PUBLIC bool webCheckSecurityToken(Web *web);

/**
    Create a login session
    @param web Web request object
    @return Allocated session object
    @stability Evolving
 */
PUBLIC WebSession *webCreateSession(Web *web);

/**
    Destroy the web session object
    @description Useful to be called as part of the user logout process
    @param web Web request object
    @stability Evolving
 */
PUBLIC void webDestroySession(Web *web);

/**
    Destroy all sessions logged in as a user
    @description webRemoveUser and a password change by webUpdateUser call this, so a removed user's
        sessions cannot authenticate a later user of the same name, and a password change ends sessions
        opened with the old password.
    @param host WebHost object
    @param username User name
    @stability Evolving
 */
PUBLIC void webDestroyUserSessions(WebHost *host, cchar *username);

/**
    Limit the sessions logged in as a user
    @description Destroys the user's least recently used sessions until at most keep remain. webLogin calls
        this with web.limits.userSessions - 1 before creating a session, so one account cannot fill the
        session table that every login shares.
    @param host WebHost object
    @param username User name
    @param keep Number of sessions to keep
    @stability Evolving
 */
PUBLIC void webTrimUserSessions(WebHost *host, cchar *username, int keep);

/**
    Get a unique security token.
    @description This will get an existing security token or create a new token if one does not exist.
        If recreate is true, the security token will be recreated.
        Use #webAddSecurityToken to add the token to the response headers.
    @param web Web object
    @param recreate Set to true to recreate the security token.
    @return The security token string. Caller must not free.
    @stability Prototype
 */
PUBLIC cchar *webGetSecurityToken(Web *web, bool recreate);

/**
    Get the session state object for the current request
    @param web Web request object
    @param create Set to true to create a new session if one does not already exist.
    @return Session object
    @stability Evolving
 */
PUBLIC WebSession *webGetSession(Web *web, int create);

/**
    Get a session variable
    @description The returned value is owned by the session. It stays valid until the request ends, even if
        the request itself logs in, logs out, rotates or destroys the session, but not after webSetSessionVar
        replaces or webRemoveSessionVar removes that variable. A session removed by another request (the
        per-user limit, expiry or eviction) is freed when the first request holding it ends. Copy the value
        to keep it longer.
    @param web Web request object
    @param name Session variable name
    @param defaultValue Default value to return if the variable does not exist
    @return Session variable value or default value if it does not exist
    @stability Evolving
 */
PUBLIC cchar *webGetSessionVar(Web *web, cchar *name, cchar *defaultValue);

/**
    Free the sessions a request removed while it ran
    @description Called when the request ends. Sessions removed while a request held them are retired
        to it so that values from webGetSessionVar remain valid until then.
    @param web Web request object
    @stability Internal
 */
PUBLIC void webFreeRetiredSessions(Web *web);

/**
    Remove a session variable
    @param web Web request object
    @param name Session variable name
    @stability Evolving
 */
PUBLIC void webRemoveSessionVar(Web *web, cchar *name);

/**
    Set a response cookie
    @description Cookies must be less than 4096 bytes in length.
    @param web Web request object
    @param name Session variable name
    @param value Session variable value
    @param path Cookie path. Defaults to "/". Must not contain control characters or ";"
    @param lifespan Session variable lifespan
    @param flags Flags to override the default cookie settings. Use WEB_COOKIE_OVERRIDE in combination with:
       WEB_COOKIE_HTTP_ONLY, WEB_COOKIE_SECURE, WEB_COOKIE_SAME_SITE.
    @return 0 if successful, otherwise a negative error code.
    @stability Prototype
 */
PUBLIC int webSetCookie(Web *web, cchar *name, cchar *value, cchar *path, Ticks lifespan, int flags);

/**
    Set a session variable name value
    @param web Web request object
    @param name Session variable name
    @param fmt Format string for the value
    @param ... Format args
    @return The value set for the variable. Caller must not free.
    @stability Evolving
 */
PUBLIC cchar *webSetSessionVar(Web *web, cchar *name, cchar *fmt, ...) PRINTF_ATTRIBUTE(3, 4);

//  Internal
PUBLIC int webInitSessions(WebHost *host);
PUBLIC void webFreeSession(WebSession *sp);

/************************************* Auth ***********************************/
/**
    Authenticate a user
    @description The user is authenticated if required by the selected request route.
    @param web Web request object
    @return True if the route does not require authentication or the user is authenticated successfully.
    @stability Evolving
 */
PUBLIC bool webAuthenticate(Web *web);

/**
    Authorize a path the request is rewritten to after routing
    @description A file the handler substitutes (directory index, pre-compressed variant) changes the
        path after the route gate ran. The route that path matches must authorize the request as well.
    @param web Web request object
    @param path Rewritten request path in URL form
    @return True if the request may proceed. Otherwise an error response has been written.
    @stability Evolving
 */
PUBLIC bool webAuthorizePath(Web *web, cchar *path);

/**
    Test whether the request may already reach a path through the route that path matches
    @description Writes no response and performs no authentication. Used to decide whether revealing a
        resource, such as redirecting to a directory, would disclose it to a request that may not enter it.
    @param web Web request object
    @param path Request path in URL form
    @return True if the destination route is public, is the current route, or the authenticated user holds its role
    @stability Evolving
 */
PUBLIC bool webMayAccessPath(Web *web, cchar *path);

/**
    Test if a user possesses the required role
    @param web Web request object
    @param role Required role.
    @return True if the user has the required role.
    @stability Evolving
 */
PUBLIC bool webCan(Web *web, cchar *role);

/**
    Test if the user has been authenticated.
    @param web Web request object
    @return True if the user has been authenticated.
    @stability Evolving
 */
PUBLIC bool webIsAuthenticated(Web *web);

/**
    Login a user. Assumes the caller has already authenticated and authorized the user.
    @description This creates a login session and defines a session cookie in the response.
    @param web Web request object
    @param username User name
    @param role Role or ability the user must hold for the login to succeed. The session records the
        user's own role, not this argument. For a user without a stored password, whose credentials the
        application manages, this is the user's current role and replaces any role bound by an earlier login.
    @return True if the login is successful
    @stability Evolving
 */
PUBLIC bool webLogin(Web *web, cchar *username, cchar *role);

/**
    Logout a user and remove the user login session.
    @param web Web request object
    @stability Evolving
 */
PUBLIC void webLogout(Web *web);

/**
    Add a user to the authentication database
    @param host WebHost object
    @param username User name
    @param password Pre-hashed password: H(username:realm:password). NULL or empty for a user without an
        HTTP credential, such as one authenticated by the application via webLogin. Such a user cannot
        authenticate by HTTP Basic or Digest.
    @param role Role name
    @return WebUser object or NULL on error
    @stability Evolving
 */
PUBLIC WebUser *webAddUser(WebHost *host, cchar *username, cchar *password, cchar *role);

/**
    Lookup a user by username
    @param host WebHost object
    @param username User name
    @return WebUser object or NULL if not found
    @stability Evolving
 */
PUBLIC WebUser *webLookupUser(WebHost *host, cchar *username);

#if ME_WEB_AUTH_DIGEST
/**
    Initialize digest authentication subsystem
    @description Starts the nonce cleanup timer for replay protection
    @param host WebHost object
    @stability Evolving
 */
PUBLIC void webInitDigestAuth(WebHost *host);
#endif

/**
    Initialize the dummy credentials used to equalize authentication timing
    @description Create dummy credentials so unknown users incur the same password-check cost, including bcrypt rounds.
    @param host WebHost object
    @stability Internal
 */
PUBLIC void webInitAuthDummy(WebHost *host);

/**
    Remove a user from the authentication database
    @param host WebHost object
    @param username User name
    @return True if removed successfully
    @stability Evolving
 */
PUBLIC bool webRemoveUser(WebHost *host, cchar *username);

/**
    Update user password and/or role
    @param host WebHost object
    @param username User name
    @param password New password (or NULL to keep existing)
    @param role New role (or NULL to keep existing)
    @return True if updated successfully
    @stability Evolving
 */
PUBLIC bool webUpdateUser(WebHost *host, cchar *username, cchar *password, cchar *role);

/**
    Check if user has required ability
    @param user WebUser object
    @param ability Required ability name
    @return True if user has the ability
    @stability Evolving
 */
PUBLIC bool webUserCan(WebUser *user, cchar *ability);

/**
    Hash a string using specified algorithm
    @param str String to hash
    @param algorithm Algorithm: "MD5" or "SHA-256"
    @return Hex-encoded hash string. Caller must free.
    @stability Evolving
 */
PUBLIC char *webHash(cchar *str, cchar *algorithm);

/**
    Hash password for storage
    @param host WebHost object
    @param username User name
    @param password Plain-text password
    @return Hex-encoded hash: H(username:realm:password). Caller must free.
    @stability Evolving
 */
PUBLIC char *webHashPassword(WebHost *host, cchar *username, cchar *password);

/**
    Check a plain-text password against a stored password hash
    @description Use this to verify credentials held in an application's own user store with the same rules
        the server applies to its configured users. The stored hash may carry an algorithm prefix: "BF1:" (bcrypt),
        "MD5:" or "SHA256:". Without a prefix, the host's configured algorithm is used. The comparison is constant
        time.
        \n\n
        If the stored value is NULL, as for an unknown user, the password is checked against a fixed decoy
        bcrypt hash with the default number of rounds and false is returned. This gives an unknown user the
        same verification cost as a known one.
    @param host WebHost object. Supplies the realm and default algorithm.
    @param username User name
    @param password Plain-text password
    @param stored Stored password hash of H(username:realm:password), as produced by webHashPassword or the
        password tool, or NULL for an unknown user
    @return True if the password matches
    @stability Evolving
 */
PUBLIC bool webCheckPassword(WebHost *host, cchar *username, cchar *password, cchar *stored);

/**
    Verify plain-text password against stored hash
    @param host WebHost object
    @param username User name
    @param password Plain-text password
    @return True if password matches
    @stability Evolving
 */
PUBLIC bool webVerifyUserPassword(WebHost *host, cchar *username, cchar *password);

/**
    Test if a user has a stored HTTP credential
    @description Users defined with a password under web.auth.users have a credential. Users created by
        webLogin for application-managed accounts do not.
    @param user WebUser object
    @return True if the user has a stored password
    @stability Evolving
 */
PUBLIC bool webUserHasCredential(WebUser *user);

/**
    Test if the client has exceeded the authentication failure limit
    @description Failures are counted per client IP address over the period web.auth.failurePeriod
        (default 5 minutes) from the first failure. A client with web.auth.maxFailures (default 10)
        failures is refused until that period ends. Set web.auth.maxFailures to zero to disable the limit.
        At most ME_WEB_MAX_AUTH_CLIENTS addresses are tracked. When more are failing, the oldest record is
        evicted and its failures are shared by every untracked address, so a client with no record is
        refused while those shared failures reach the limit.
        HTTP Basic and Digest authentication apply this check. Application login handlers should call it
        before verifying credentials and refuse the request with status 429 if it returns true.
    @param web Web request object
    @return True if further authentication attempts from this client must be refused
    @stability Evolving
 */
PUBLIC bool webAuthBlocked(Web *web);

/**
    Get the client address used for per-client accounting
    @description Returns the socket peer address. When the peer is listed in web.proxies, the client is
        the address that proxy appended as the last entry of the last X-Forwarded-For field; earlier entries
        are client supplied and ignored. X-Forwarded-For is never read from a peer not listed in web.proxies.
    @param web Web request object
    @param ip Buffer to receive the address
    @param ipLen Size of the buffer
    @return True if an address was determined
    @stability Evolving
 */
PUBLIC bool webGetClientAddress(Web *web, char *ip, size_t ipLen);

/**
    Reduce a client address to the key used for per-client accounting
    @description An IPv6 address is reduced to its /64 prefix, which one subscriber commonly holds whole.
        Other addresses are their own key.
    @param address Numeric client address
    @param key Buffer to receive the key
    @param keyLen Size of the key buffer
    @return True if the key was written
    @stability Internal
 */
PUBLIC bool webGetAddressKey(cchar *address, char *key, size_t keyLen);

/**
    Test if an address is a trusted proxy listed in web.proxies
    @param host Host object
    @param address Numeric peer address
    @return True if the address is a configured proxy
    @stability Internal
 */
PUBLIC bool webIsTrustedProxy(WebHost *host, cchar *address);

/**
    Release the per-client connection count of an admitted connection
    @description Called once when a dispatched connection's socket is freed. Connections freed before
        dispatch are released by the listener's release callback.
    @param host Host object
    @param sock Accepted socket
    @stability Internal
 */
PUBLIC void webReleaseClient(WebHost *host, RSocket *sock);

/**
    Get the key that per-client accounting groups a client under
    @description The client address from webGetClientAddress, with an IPv6 address reduced to its /64 prefix,
        since one subscriber commonly holds a whole /64. Authentication failure throttling and anonymous
        session eviction both key on this.
    @param web Web request object
    @param ip Buffer to receive the key
    @param ipLen Size of the buffer
    @return True if a key was determined
    @stability Evolving
 */
PUBLIC bool webGetClientKey(Web *web, char *ip, size_t ipLen);

/**
    Record an authentication failure for the client
    @description Counts toward the limit tested by webAuthBlocked. Call once per failed login.
    @param web Web request object
    @stability Evolving
 */
PUBLIC void webAuthFailed(Web *web);

/**
    Decode Base64 string
    @param str Base64-encoded string
    @return Decoded string. Caller must free.
    @stability Evolving
 */
PUBLIC char *webDecode64(cchar *str);

/**
    Encode string as Base64
    @param str String to encode
    @return Base64-encoded string. Caller must free.
    @stability Evolving
 */
PUBLIC char *webEncode64(cchar *str);

#if ME_WEB_HTTP_AUTH
/**
    Perform HTTP authentication (Basic or Digest)
    @description Authenticates the request using HTTP Basic or Digest authentication from the Authorization header.
        Sends appropriate WWW-Authenticate challenge if authentication fails.
    @param web Web request object
    @return True if authenticated and authorized for the route
    @stability Evolving
 */
PUBLIC bool webHttpAuthenticate(Web *web);
#endif /* ME_WEB_HTTP_AUTH */

/**
    Define a request hook
    @description The request hook will be invoked for important request events during the lifecycle of processing the
        request.
    @param host WebHost object
    @param hook Callback hook function
    @stability Evolving
 */
PUBLIC void webSetHook(WebHost *host, WebHook hook);

//  Internal
PUBLIC int webHook(Web *web, int event);

/********************************* Web Sockets ********************************/
#if ME_COM_WEBSOCK
/**
    Upgrade a HTTP connection connection to use WebSockets
    @description This responds to a request to upgrade the connection use WebSockets.
    This routine will be invoked automatically when the WebSocket upgrade request is received.
    Uses should not call this routine directly.
    @param web Web object
    @return Return Zero if the connection upgrade can be requested.
    @stability Evolving
    @internal
 */
PUBLIC int webUpgradeSocket(Web *web);
#endif /* ME_COM_WEBSOCK */

/************************************ Misc ************************************/

/**
    Convert a time to an HTTP date string
    @description Convert a Unix timestamp to a properly formatted HTTP date string
        suitable for use in HTTP headers like Last-Modified or Expires. The format
        follows RFC 2822 specifications.
    @param when Unix timestamp to convert
    @return Pointer to an allocated HTTP date string. Caller must free.
    @stability Evolving
 */
PUBLIC char *webHttpDate(time_t when);

/**
    Check if currentEtag matches any ETag in the If-None-Match list
    @description Compares the current resource ETag against the list of ETags provided in the
        If-None-Match header. Handles wildcard (*) matching. If-Match is evaluated by webCheckPreconditions.
    @param web Web request object
    @param currentEtag Current ETag of the resource
    @return True if there is a match, false otherwise
    @stability Evolving
 */
PUBLIC bool webMatchEtag(Web *web, cchar *currentEtag);

/**
    Check if resource was modified based on If-Modified-Since or If-Unmodified-Since
    @description Evaluates time-based conditional request headers per RFC 9110. Each present header
        must hold: If-Modified-Since requires the resource modified after its time, If-Unmodified-Since
        requires it not modified after its time.
    @param web Web request object
    @param mtime Modification time of the resource
    @return True if the condition evaluates to true per RFC 7232
    @stability Evolving
 */
PUBLIC bool webMatchModified(Web *web, time_t mtime);

/**
    Determine if 304 Not Modified should be returned
    @description Per RFC 7232 section 6, determines if content has not been modified
        based on If-None-Match and If-Modified-Since headers. If-None-Match takes
        precedence over If-Modified-Since. Only applicable to GET and HEAD requests.
    @param web Web request object
    @param currentEtag Current ETag of the resource
    @param mtime Modification time of the resource
    @return True if 304 Not Modified should be returned, false otherwise
    @stability Evolving
 */
PUBLIC bool webContentNotModified(Web *web, cchar *currentEtag, time_t mtime);

/**
    Evaluate the request preconditions
    @description Evaluates If-Match, If-Unmodified-Since, If-None-Match and If-Modified-Since in the
        order of RFC 9110 section 13.2.2. Each header is evaluated against its own value.
    @param web Web request object
    @param currentEtag Current unquoted ETag of the resource, or NULL if it does not exist
    @param mtime Modification time of the resource
    @param exists True if the resource currently exists
    @return Zero to proceed with the request, 304 for Not Modified or 412 for Precondition Failed
    @stability Evolving
 */
PUBLIC int webCheckPreconditions(Web *web, cchar *currentEtag, time_t mtime, bool exists);

/**
    Decode a URL-encoded string
    @description Decode URL percent-encoded characters in place. Converts sequences
        like %20 back to their original characters. The string is modified in-place.
    @param str URL-encoded string to decode (modified in place)
    @return Pointer to the same string buffer after decoding.
    @stability Evolving
 */
PUBLIC char *webDecode(char *str);

/**
    Decode a URI path in-situ
    @description Percent-decode a path. Unlike webDecode, "+" is left as a literal plus, which is
        what RFC 3986 requires for a path: the plus-means-space rule applies only to
        application/x-www-form-urlencoded query and form data. Decoding a path with the form rule
        aliases distinct URLs onto one file and evades route policy keyed on the path.
    @param str String to decode, modified in place
    @return The decoded string
    @stability Evolving
 */
PUBLIC char *webDecodePath(char *str);

/**
    Encode a URL string
    @description URL-encode a string by converting special characters to percent-encoded
        sequences (e.g., space becomes %20). This creates a new allocated string.
    @param uri String to URL-encode
    @return Newly allocated URL-encoded string. Caller must free.
    @stability Evolving
 */
PUBLIC char *webEncode(cchar *uri);

/**
    Encode a URI or a decoded URI component for use in a header
    @description With component true, the input is decoded text and every byte outside the URI
        character set is percent-encoded, including "%", "?" and "#". With component false, the
        input is an already encoded URI: existing escapes and delimiters are kept and only bytes
        that cannot appear in a URI (controls, space, non-ASCII and unsafe punctuation) are encoded.
    @param uri String to encode
    @param component True if uri is a decoded component, false if it is an encoded URI
    @return Newly allocated encoded string. Caller must free.
    @stability Evolving
 */
PUBLIC char *webEncodeUri(cchar *uri, bool component);

/**
    Redact credentials from a header block for logging
    @description Return a copy of a header block with the values of Authorization,
        Proxy-Authorization, Cookie and Set-Cookie replaced by "[redacted]". Other lines and the
        line endings are unchanged. Used by the --show and log.show header dumps.
    @param headers Header block of "Name: value" lines separated by CRLF or LF
    @return Newly allocated redacted header block. Caller must free.
    @stability Evolving
 */
PUBLIC char *webRedactHeaders(cchar *headers);

/**
    Escape HTML special characters
    @description Escape HTML special characters (&, <, >, ", ') to their HTML entity
        equivalents to prevent XSS attacks and ensure proper HTML rendering.
    @param html HTML string to escape
    @return Newly allocated escaped HTML string. Caller must free.
    @stability Evolving
 */
PUBLIC char *webEscapeHtml(cchar *html);

/**
    Get a status message corresponding to a HTTP status code.
    @param status HTTP status code.
    @return A status message. Caller must not free.
    @stability Evolving
 */
PUBLIC cchar *webGetStatusMsg(int status);

/**
    Test if a path names a Windows reserved device
    @description Win32 resolves CON, PRN, AUX, NUL, COM1-COM9 and LPT1-LPT9 to a device in every directory,
        with any extension and with trailing dots or spaces. Every segment of the path is tested.
    @param path Path in URL form. Backslashes are treated as separators.
    @return True if any segment names a reserved device
    @stability Evolving
 */
PUBLIC bool webIsDeviceName(cchar *path);

/**
    Normalize a URL path.
    @description Normalize a path to remove "./",  "../" and redundant separators. This does not make an absolute path
        and does not map separators or change case. This validates the path and expects it to begin with "/".
    @param path Path string to normalize.
    @return An allocated path. Caller must free.
    @stability Evolving
 */
PUBLIC char *webNormalizePath(cchar *path);

/**
    Validate a controller/action against the API signatures.
    @description This routine will check the request controller and action against the API signatures.
        If the request is valid, it will return true. Otherwise, it will return false.
    @param web Web object
    @param controller Controller name
    @param action Action name
    @return True if the request is valid.
    @stability Evolving
 */
PUBLIC bool webValidateControllerAction(Web *web, cchar *controller, cchar *action);

//  DEPRECATED - use webValidateControllerAction() instead
#define webCheckRequest webValidateControllerAction

/**
    Validate a URL
    @description Check a url for invalid characters.
    @param uri Url path.
    @return True if the url contains only valid characters.
    @stability Evolving
 */
PUBLIC bool webValidatePath(cchar *uri);

#if ME_COM_SSL
/* Internal */
PUBLIC int webSecureEndpoint(WebListen *listen);
#endif

#ifdef __cplusplus
}
#endif

#endif /* ME_COM_WEB */
#endif /* _h_WEB */

/*
    Copyright (c) Embedthis Pty Ltd. All Rights Reserved.
    This is proprietary software and requires a commercial license from the author.
 */
