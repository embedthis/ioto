# Ioto Device Agent 3.2.0 Release Notes

Release Date: December 7, 2026

## Recommended Action

- [ ] Optional Upgrade -- Upgrade only if convenient
- [ ] Recommended Upgrade -- Upgrade recommended but not essential
- [x] **Essential Upgrade** -- All users strongly advised to upgrade

## What's New in 3.2.0

3.2.0 is a security and hardening release, and the first release since 3.1.0. Security audits of the agent, its build configuration, its application templates and every module it vendors were run against the shipped code, and the defects they found are fixed in the owning modules and imported. The default build is now a hardened release build, the application templates ship with secure defaults and seed no accounts, login failures are limited per client address, and the configuration loader reports unrecognised keys instead of ignoring them. The test suite gained sustained-load and stress groups that run the assembled agent as a process. The commercial distribution carries the CRA Annex II user information and a software bill of materials generated from the source tree.

### Security

Fixed in this release. Each was verified against the shipped code and carries a regression test in the owning module.

- An authentication bypass in Blowfish (`BF1:`) password verification: a username and realm totalling 53 characters or more displaced the password from the key schedule, so any password authenticated. Over-long keys are now refused rather than truncated.
- Case-variant and Unicode-variant request paths bypassed route role authorization on case-insensitive file systems. Authorization is now applied to the resolved path.
- A server https listener set the process-global peer-verification default to off, disabling certificate verification on every outbound TLS connection made by the agent.
- Revoked certificates were accepted: the revocation list was loaded but never consulted. CRL checking is now enforced when a revocation list is configured.
- An out-of-bounds read on an empty `Authorization: Basic` header, reachable before authentication.
- A chunk-size line of 32 or more characters was truncated and the body silently dropped with a 200, a request-smuggling primitive behind a proxy. Chunk sizes are now parsed with a range check.
- Only an exact `chunked` Transfer-Encoding was honoured, so a compound value bypassed the Content-Length and Transfer-Encoding conflict check. Unrecognised encodings are now rejected.
- Chunked framing accepted a bare CR in the size line and left trailers unparsed, so a trailer could swallow the next pipelined request.
- A FIFO or device node in the document root wedged the single-threaded server on one unauthenticated request. The file handler now refuses non-regular files.
- Anonymous requests could fill the session table and lock out every login. The default limit is raised, expired sessions are swept on demand, and an unauthenticated session is evicted before a login is refused.
- Fragmented WebSocket messages were not bounded by `maxMessage`.
- A cookie Max-Age was passed to a `%d` conversion as a 64-bit value, corrupting every following argument on 32-bit targets; response Content-Length had the same defect.
- Duplicate multipart part names orphaned an upload, leaking a descriptor and a temporary file per request.
- A fiber-lifetime use-after-free of the request role when the session cache was pruned while a request was blocked.
- Format-string and printf-attribute defects across the runtime, url, json, mqtt and db modules, found by enforcing `PRINTF_ATTRIBUTE` on every wrapper.
- Thirteen `ctype` calls with a plain signed character, undefined behaviour for bytes above 0x7f.
- An https endpoint whose certificate failed to load listened without TLS; the failure is now fatal.
- The OpenSSL backend enforced no minimum TLS version. TLS 1.2 is now the floor on both backends.
- Authentication hash preimages were assembled in fixed 512 and 1024-byte buffers that truncated silently, so two different passwords under a long username could hash alike. Preimages are now built to size.
- The file handler applies a deny-by-default filename policy: dotfiles, `.git`, `.env`, backup and source files under the document root are refused.
- A request that timed out before any response was closed silently. A 408 is now sent.
- Route matching folds case when the document file system does, so a case-variant path matches the same route as the canonical one.
- A WebSocket client frame whose mask could not be generated was sent with stack residue as the mask. The send now fails with an internal error.
- The HTTP client reused a connection after an HTTP/1.0 request, so the next request on the same client object could be written to a connection the server had already closed. HTTP/1.0 requests and HTTP/1.0 responses now close the connection.
- The random-byte source read `/dev/random`, could overrun its buffer and spun on end-of-file. It now uses `getentropy()` where available and `/dev/urandom` otherwise, and refuses to generate a salt when no entropy is available.
- Enabling `web.signatures` validated nothing unless each route also set an undocumented `validate` flag. Requests that resolve to a signature are now validated whenever signatures are enabled.
- The request-direction signature filter never removed anything, so fields a signature excluded or restricted by role still reached the handler. Those fields are now removed before the handler runs.
- The request signature was looked up on the un-normalised URL while routing used the normalised path, so a dot segment could skip validation and its role checks. The lookup now uses the normalised path.
- A request whose query satisfied the route's query signature skipped validation of its body, and filtering a nested field stopped validation of every later field.
- A signature method with a `role` but no request or response block was not role-enforced, so anonymous requests reached it.
- A number field in a signature accepted strings such as `1-2` or `+-e`.
- `webWriteValidatedItems` with signatures disabled sent no response and held the connection until the timeout. It now writes the items.
- Two database defects: a caller-supplied sort key or type gave cross-model read, write and delete through any API that passed request properties to the database, and a sort key containing a template token became an empty-prefix query that matched every item. Keys are now derived from the schema and prefix searches require a literal prefix.
- The release build configuration did not compile, so every build was a debug build, and the debug build registered an unauthenticated test action table. The default build is now release.
- The fiber ceiling defaulted to 4, so four half-sent requests denied service to the whole agent. It is now derived from `web.limits.connections`. The standalone `web` command had the same default and is fixed the same way.
- The sample and reference `web.json5` were nested one level too deep, so route initialisation failed open to an unauthenticated catch-all file route.
- The `http` template shipped three working accounts with the published password "demo", one with an undocumented super role. Templates seed no accounts, and the built-in login refuses that password and names each such account in the startup log.
- A 37-byte unauthenticated request crashed the `unit` test application through a NULL WebSocket dereference.
- The standalone `web` command fell back to a built-in configuration serving files anonymously on every interface when its configuration was missing or unparseable. It now refuses to start.
- A server started as root could not start on Debian or Ubuntu. The privilege drop assumed a group named after the user; those distributions give `nobody` the primary group `nogroup`. The group is now taken from the resolved user.
- A server started as root could not accept uploads. The upload directory was validated against the pre-drop identity, so a directory that passed the check at startup was unwritable once privileges were dropped.
- A device credential used for manual broker testing was removed from the repository, and the build now refuses to package any private key. The credential authenticated only to a test account that is being decommissioned.
- Item responses wrote a borrowed buffer across a fiber yield, so a response suspended on a full socket could send freed memory.
- Users created through the web login API got an empty stored password, which Digest authentication accepted.
- A failed body drain after an early error stranded the connection slot, and keep-alive handlers stayed armed during later pipelined requests.
- A WebSocket frame containing a NUL byte was delivered with a length beyond its allocation.
- The HTTP client underflowed on an empty header value, and an SSE callback that freed its client caused a double free.
- The runtime's template expander read past an unterminated `${`, `printf` could hang on a full bounded buffer, and the TLS handshake ignored its deadline.
- Unknown users skipped the password check at login and the only throttle was a fixed delay, which leaked which accounts exist. Unknown users are now checked against a decoy, and failures are limited per client address. The password work is equal only for accounts stored as `BF1:` hashes at the `password` utility's default cost; see Known Limitations.
- Removing or demoting a user did not revoke their cached role or sessions, and changing a database user's password or name left that user's sessions open. Each now ends the user's sessions.
- When an application installed `webLoginUser` itself rather than through `web.auth.login`, a demoted or removed database user kept its session until it timed out. The User table is now watched on both paths.
- One account could fill the session table with logins, so every later login, including an administrator's, was refused. A user now holds at most `web.limits.userSessions` sessions.
- Multipart form fields were held in memory without a byte limit. They are now bounded by `web.limits.body`.
- A TLS connection that opened and sent nothing held a fiber for 30 seconds before `web.limits.connections` was applied, so a few idle connections to an https port stopped the whole agent. Connections still in their TLS handshake now count against `web.limits.connections` and are bounded by `web.timeouts.parse`.
- A request target that was not origin-form, such as `GET admin/secret.html`, bypassed the role of the route protecting that path. It is now refused.
- A database user could log in under the name of a user defined with a password in `web.json5`.
- The `http` template's `getAuth` built its JSON without escaping, and its own login handler could enumerate users and return the password hash. The handler is removed in favour of the built-in login.
- Refused authentications and failed logins are now logged at `info` under the `auth` source, with the client address and route, never the credentials.
- Logout accepted GET, so a cross-site link could log a user out.
- ESP32: certificate validity dates were not checked, the firmware lacked stack protection, and the build installed the published test key in non-development profiles.
- A client cycling through more addresses than the authentication failure limit tracks (256) was never limited. Failures of a forgotten address now count against every address the limit is not tracking.
- One client address could hold every connection slot with silent TLS handshakes or partial request lines. Each client is now held to `web.limits.connectionsPerClient`.
- Without `web.name`, a redirect to a path named the backend's scheme, address and port, so behind a TLS proxy it disclosed the backend and downgraded to http. It is now a relative reference.
- On a vendor-maintained OpenSSL 3.0, a TLS 1.3 client could choose the ffdhe8192 key exchange, costing the agent about half a second of CPU per handshake. Key exchange is now limited to elliptic curve groups on every TLS stack.
- An error response sent before the request body was read, such as a refused upload, could be discarded by a Windows client because the connection was reset. The agent now finishes the connection in order.
- `reset()` restored the database with group-readable permissions, and `state/` was created under the caller's umask.
- A refused request with an unread body held its fiber until `web.timeouts.request`. It is now closed within `web.timeouts.receive`.
- Digest nonces signed with a configured `web.auth.secret` stayed valid across restarts and across instances sharing the secret. They are now bound to the running process.
- A WebSocket upgrade accepted any `Sec-WebSocket-Version` of 13 or above. Only 13 is accepted; others get `426`.
- Idle keep-alive connections kept the buffers grown by their last request.
- A WebSocket close the peer never acknowledged was never timed out, and the close event passed an unterminated reason buffer.
- The HTTP client answered a refused Digest challenge on the next request, delivered bytes beyond `Content-Length`, and let a header such as `X-Forwarded-Host` suppress the generated `Host` or `Authorization` header.
- The MQTT client's inbound QoS 2 state and outbound queue had no bound, an acknowledgement for an unsent message was accepted, and `mqttFree` during a throttled publish freed the client under it.
- The database could not replay a journalled item of exactly the maximum item size, `undefined` passed required and type checks, `dbSetField` bypassed schema validation, and context properties did not filter reads made with no other properties.
- `jsonBlend` left a replaced container's children in the tree, so blending a scalar over an object promoted its nested properties.
- After a TLS connection was closed, freeing it wrote a TLS shutdown to whatever descriptor had reused the number.
- The OpenAI client acted on error responses as if they had succeeded, including dispatching agent tool callbacks.
- `cryptMatch` treated NULL as an empty string, and MbedTLS builds ignored library errors in public key export, Base64 and signing.
- 64-bit MIPS and PowerPC builds selected the 32-bit fiber context backend.
- A cron schedule with a month above 12 hung the agent. Out-of-range or malformed schedule fields are now rejected.
- `sfmt` with a null format read a variadic argument the caller never passed, and `rFileExists` and `rGetFileSize` passed a null path to `stat`. A null format now yields an empty string and a null path is not found.

### New Features

- **Secure-by-default application templates.** `apps/blank`, `apps/http` and `apps/unit` bind the loopback interface on an unprivileged port, carry baseline security headers, connection limits and finite timeouts, and open with a comment stating what must change before a device leaves a trusted network.
- **Configuration validation.** An unrecognised route or configuration key is reported at startup with the route it appeared in, so a mistyped `role` or `authType` is visible rather than silently ignored.
- **Authentication failure limit.** Failed HTTP Basic, Digest and built-in login attempts are limited per client address (`web.auth.maxFailures`, `web.auth.failurePeriod`).
- **Reverse proxies.** `web.proxies` lists trusted proxies whose `X-Forwarded-For` names the client for the failure limit and the `auth` log, and `web.sessions.secure: 'always'` marks session cookies `Secure` behind a TLS-terminating proxy.
- **Soak and stress test groups.** `test/soak` runs the built agent under a mixed workload for a depth-scaled duration and reports its resident set, descriptors, database size and session count with bounded-growth assertions; `test/stress` scales request sizes and session counts with `tm --depth`. See `test/README.md`.

### Improvements

- **Hardened builds.** The generated Linux and FreeBSD projects compile with `-fstack-protector-strong -fstack-clash-protection -fPIE` and link with `-pie -z relro -z now -z noexecstack`, and their release configurations add `-D_FORTIFY_SOURCE=3`. macOS builds use `-fstack-protector-strong` with the platform's PIE and fortify defaults. Unix builds zero-initialise automatic variables where the compiler supports it. Windows executables link with `/guard:cf /CETCOMPAT` and the dynamic CRT, so Windows Update services CRT security fixes.
- **Warning-free builds are enforced.** The test suite fails on any compiler warning in the debug, release or MbedTLS configurations.
- **Generated SBOM.** The CycloneDX SBOM is generated from the source tree with a SHA-256 for each vendored file, and records the third-party code each module carries.
- **TLS floors stated.** OpenSSL 3.5 (or a vendor-maintained 3.0 or later, with `ME_R_TLS_VENDOR_OPENSSL=1`) and MbedTLS 3.6.7 are enforced at compile time and stated in the README, the SBOM and the ESP-IDF manifests. CI builds and tests MbedTLS 3.6.7.
- **CA bundle.** The bundled Mozilla CA bundle is checked for freshness, and the build no longer fetches an unverified copy.
- The vendored module test suites are carried in the agent and verified against their modules, so a test added upstream reaches the agent and a vendored copy that drifts is reported.
- Security fuzzing harnesses for Digest authentication, chunk desynchronisation and keep-alive reset.
- The database module's portable on-disk format, oversize-record rejection, journal retention and size limits, and checkpoint durability fixes.
- Range requests are coalesced, HEAD inherits every route that allows GET, and control characters in a decoded path are rejected.
- `ioto --background` daemonizes correctly on macOS and FreeBSD.
- Applications relink when `libioto.a` changes.
- The `stdout` and `stderr` log paths always mean the console.
- Windows: applications start, because the generated schema no longer carries a byte order mark.
- The `http` template's pages run under its Content Security Policy.
- A restarted web host resumes pruning expired sessions, and a start that cannot bind every endpoint leaves no endpoint listening.
- The samples link against the TLS stack `libioto.a` was built with, so they build with MbedTLS.
- The TLS selection documentation gives the premake regeneration procedure; `make` variables do not select the TLS stack.
- The source distribution is staged from the git index and no longer carries internal working material.

### Breaking Changes

- **The default build is release.** `make` and `make.bat` build release. Use `make OPTIMIZE=debug` or `make.bat debug` for a debug build. `make test` still builds debug.
- **Template defaults changed.** An application built from a template unchanged now listens on `127.0.0.1` only and requires a `role` on every non-public route. A deployment that relied on the old open defaults must set `listen` and route roles explicitly in `web.json5`.
- **Unrecognised configuration keys are reported.** Configurations with misspelled keys that previously loaded silently now log a warning naming the key. The key is still ignored; review the startup log.
- **Over-long Blowfish keys are refused.** A `BF1:` user whose username and realm together exceed 53 characters can no longer be created or verified. Shorten the identity or use `SHA256:`.
- **TLS 1.2 minimum.** Clients that negotiate only TLS 1.0 or 1.1 are refused.
- **Signatures are validated by default.** With `web.signatures.enable` set, every request that resolves to a signature is validated, and one that does not conform gets a 400. An application that loaded a signatures file without enforcing it will start refusing non-conforming requests. Set `validate: false` on a route to exempt it.
- **Deny-by-default filenames.** The file handler refuses dot-files, `.git`, `.env`, editor backups and source maps. Configuring `web.deny` replaces the built-in list rather than adding to it, so a custom list must keep `.*` or dot-files are served; the server logs a notice when it is missing.
- **Logout requires POST.** A client that logs out with GET must use POST.
- **The `web` command refuses to start without a valid configuration.** Supply a `web.json5`; there is no built-in fallback.
- **The agent no longer overrides `web.upload.dir`.** With none configured, uploads go to the private `@state/uploads` directory.
- **The AI endpoint is read from `ai.endpoint`.** Move a top-level `endpoint` key there.
- **The built-in login verifies database passwords over `username:realm:password`,** as HTTP Basic does, so a hash made by the `password` utility logs in and a hash made over the bare password does not. The utility's default realm is now `web`, the server's default, instead of `example.com`.
- **One user holds at most 10 sessions.** A login beyond `web.limits.userSessions` (default 10) ends that user's least recently used session.
- **Connections are limited per client address.** One address, or one IPv6 /64, holds at most `web.limits.connectionsPerClient` connections (default a tenth of `web.limits.connections`, at least 10), counting TLS handshakes in progress. Addresses in `web.proxies` are exempt. Set it to 0 to disable.
- **Failed authentications are limited per client address.** After `web.auth.maxFailures` failures (default 10) within `web.auth.failurePeriod` (default 5 minutes), HTTP Basic, Digest and built-in login attempts from that address get a `429` until the period ends. Set `maxFailures` to 0 to disable.
- **Redirects to a path are relative without `web.name`.** A configured redirect or `webRedirect` target with no scheme, host or port gets a relative `Location`. Set `web.name` for an absolute one.
- **WebSocket upgrades require version 13.** A missing or other `Sec-WebSocket-Version` gets `426`, not `400`.
- **Digest nonces do not survive a restart.** Clients re-authenticate once after the agent restarts.
- **`mqttPublish` can return `R_ERR_TOO_MANY`** when 256 messages are queued (`mqttSetMaxQueue` changes the limit). Treat it as back-pressure. A broker that leaves 64 inbound QoS 2 messages unreleased, or acknowledges an unsent message, now fails the connection.
- **`dbSetField` and its typed variants validate against the schema.** They return NULL for an undeclared field, a value outside the enum, or a value of the wrong type.
- **Blending a scalar over an object or array replaces the whole container.** A `-` (replace) blend always yields a string.
- **The OpenAI client returns NULL for an empty or non-object response,** and an error object for a non-200 status.
- **MbedTLS builds: `rSign` returns the signature length** and takes the signature buffer size.
- **Cron schedules are range-checked.** A schedule with an out-of-range or malformed field is rejected rather than accepted.

### Vulnerability Disposition

All findings of the security audits and every SBOM component are reviewed and dispositioned. No security finding is open in the agent or in any module it vendors. CVE-2026-54412 in MQTT-C, portions of which the MQTT client carries, does not affect Ioto: its client bounds the topic length and packet identifier that the CVE underflows. No third-party component carries a known exploitable vulnerability at time of release. Defects in Ioto's own code that narrow a documented security property are listed under Known Limitations, with the configuration that avoids each.

### Known Limitations

- The authentication failure limit tracks at most 256 client addresses. Beyond that, a client cycling addresses also gets `429` for clients that have never failed until `web.auth.failurePeriod` ends. IPv6 clients are keyed by /64 on Linux, macOS and FreeBSD only.
- Unknown-user password work is not equalised when the realm is longer than 14 characters, or for Digest authentication.
- A chunked request body refused before it is read (`401`, `404`, `405`, `413`, `414`) is read and discarded to its end, bounded by `web.timeouts.receive`.
- On an `xsrf: true` route, a client creating sessions fast enough evicts another client's pre-login session, whose login is then refused until it fetches a new token.
- The per-client connection limit does not stop a distributed source.

### Compatibility

- Platform support: Tier 1 (tested every release) Linux, macOS, Windows. Tier 2 (supported, customer-verified per release) ESP32, FreeBSD, FreeRTOS, VxWorks. Tier 3: customer ports.
- TLS: OpenSSL 3.5 or later (3.0 or later only from a vendor that maintains it, built with `ME_R_TLS_VENDOR_OPENSSL=1`), or MbedTLS 3.6.7 or later in the 3.x line. MbedTLS 4.x is not supported.
- API: source compatible with 3.1.0, except for the changes listed above.
- Module versions: r 1.10.5, url 1.4.7, web 1.5.7, json 1.2.9, crypt 1.2.7, db 1.2.9, mqtt 1.3.4, websock 1.2.7, openai 1.2.6, osdep 1.2.5, uctx 1.2.5, certs 1.3.4.

## Upgrade Instructions

1. Verify the archive with `shasum -a 256 -c SHA256SUMS`.
2. Back up your configuration and state directory.
3. Rebuild with `make clean && make`. If you relied on the default build being debug, build with `OPTIMIZE=debug`.
4. Review your `web.json5` against the template changes above: `listen`, route roles, and any warnings the startup log now reports.
5. If the device was built from the 3.1.x `http` template, delete or re-password the `admin`, `guest` and `super` accounts in the `User` table (or remove `state/db/` if the database holds nothing else) before redeploying. The template's seed data is loaded only into an empty `User` table, so an upgrade in place keeps them, and their password "demo" is published.
6. If you use `BF1:` passwords, confirm no username and realm together exceed 53 characters. If your application creates `BF1:` hashes for database users itself, make them over `username:realm:password` and re-hash existing ones. Hashes made with the `password` utility's old default realm `example.com` need that realm configured or a re-hash.
7. If you enable `web.signatures`, test your clients against the signatures file, which is now enforced, and set `validate: false` on any route that must stay unvalidated.
8. If you serve files whose names start with a dot or end in a backup suffix, such as `.well-known/`, configure `web.deny` with the full list of patterns you still want refused. Omitting `.*` serves every dot-file, including `.env` and `.git/`.
9. If you call logout with GET, change it to POST.
10. If you start the `web` command without a configuration file, supply one.
11. If you set a top-level `endpoint` for the AI service, move it to `ai.endpoint`.
12. Review `web.auth.maxFailures`, `web.auth.failurePeriod` and `web.limits.connectionsPerClient` for your deployment, and list any reverse proxy in `web.proxies`.
13. Rebuild your firmware and distribute it through your own update mechanism.

## Download

Download from the [Builder Site](https://admin.embedthis.com/product). Verify the archive with `shasum -a 256 -c SHA256SUMS`.

## Documentation

Full documentation available at: https://www.embedthis.com/doc/

## Support

- Documentation: https://www.embedthis.com/doc/
- Security: security@embedthis.com

## EU Cyber Resilience Act

The commercial source distribution carries the Annex II user information as `doc/user-information.md`, the EU Declaration of Conformity as `doc/declaration-of-conformity.md`, and the SBOM as `doc/sbom.json`. The open source release in the public GitHub repository carries none of them: a manufacturer that integrates it into a product placed on the EU market is responsible for that product's conformity.
