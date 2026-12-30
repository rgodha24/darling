# Darling for macOS CI jobs on arm64 Linux

**This is the branch `arm64-ci-swift`**: `arm64-ci` plus 48 commits for the Swift view of CoreGraphics, Foundation, AppKit and SwiftUI. Use `arm64-ci` unless you need them. This branch is less tested: 22 of the 24 projects below (not pi and Apktool) were run once on it, for arm64 only, and passed, before the last fix (a crash when a thread ends while another joins it) was added; it was not built again since. What the text below says about three runs, x86-64 and the small tests is about `arm64-ci`.

Before you install it over another build, delete `<prefix>/libexec/darling/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk`, and in the guest `~/.cache/clang` and the `.build` folders of Swift packages. Old module maps there make the Swift compiler crash.

This branch is Darling (darlinghq/darling, commit cca9d807b4) with fixes that let the macOS CI jobs of open source projects run on arm64 Linux.
It is an experiment, not a release, and not an official Darling branch. No Apple software is needed or included.

The changed submodules are the `submodules/...` branches of this repository, each on top of its upstream history. `.gitmodules` names them.

## Build

Ubuntu 26.04 on arm64 with a 4 KB page kernel (tested on AWS Graviton4), 8 CPUs, about 60 GB of disk. Install the build dependencies with `sudo mk-build-deps -i -r debian/control` (packages devscripts and equivs), and git-lfs, ninja-build, gperf, unifdef, ruby.
libxxhash-dev, lld and llvm-readtapi (package llvm) are needed too. Unpack the Swift 6.3.3 toolchain for Debian 12 aarch64 from swift.org in /opt.

    git clone --recursive -b arm64-ci-swift https://github.com/rgodha24/darling.git && cd darling

    # FEX, which runs the x86-64 programs
    git init ~/FEX-src && git -C ~/FEX-src fetch --depth 1 https://github.com/FEX-Emu/FEX $(cat src/startup/mldr/emu/fex/FEX_VERSION)
    git -C ~/FEX-src checkout FETCH_HEAD
    git -C ~/FEX-src submodule update --init --depth 1 External/fmt External/range-v3 External/unordered_dense Source/Common/cpp-optparse
    tests/mldr/build-fex-for-shim.sh ~/FEX-src ~/FEX-build

    mkdir build && cd build
    cmake .. -GNinja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_INSTALL_PREFIX=/opt/darling \
      -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ \
      -DCMAKE_C_FLAGS_INIT=-Wno-incompatible-pointer-types -DCMAKE_CXX_FLAGS_INIT=-Wno-incompatible-pointer-types \
      -DDARLING_ARCHS="arm64;x86_64" -DWITH_FEXCORE=ON -DFEXCORE_SOURCE_DIR=$HOME/FEX-src -DFEXCORE_BUILD_DIR=$HOME/FEX-build \
      -DDARLING_NO_DSYM=ON -DDARLING_SWIFT_WMO=ON -DSWIFT_TOOLCHAIN=/opt/swift-6.3.3-RELEASE-debian12-aarch64
    ninja && sudo ninja install

For arm64 programs only, use -DDARLING_ARCHS=arm64 and leave FEX and its three options out. That halves the build.

If a link step fails because a library is not built yet, run `ninja` again. Install into an empty prefix: files of an older install that this one no longer has stay there and can break linking.

Host settings some programs need:

    sudo sysctl net.ipv4.ping_group_range="0 2147483647"   # ping
    sudo chmod 666 /dev/udmabuf                            # Metal surfaces

    # logind deletes a user's System V semaphores and /dev/shm files when the last login session ends
    echo RemoveIPC=no | sudo tee -a /etc/systemd/logind.conf && sudo systemctl restart systemd-logind

Keep one `darling shell sleep 1000000` running as its own service: the first shell starts Darling's server, and the server ends with it.

utun interfaces, routes and bpf need network rights. Start that first shell as

    sudo setpriv --reuid $USER --regid $USER --init-groups --inh-caps +net_admin,+net_raw env HOME=$HOME /opt/darling/bin/darling shell sleep 1000000

Programs inside can then change the network of the host. Do it only on a dedicated machine or in a network namespace that is there for this. Everything else runs without these two rights.

A user's temporary folder is `getconf DARWIN_USER_TEMP_DIR`. It is emptied each time Darling starts, as macOS does at boot.

### The shared library cache

Darling builds a dyld shared cache of its own libraries at the first start and after each install (`System/Library/dyld` in the prefix, about 260 MB). It is on by default, because starting a program is much of the time of a CI job made of many small commands. Compiled Swift programs used to crash with it; that is fixed and tested here with it on. To compare, run a program with `DYLD_SHARED_REGION=avoid`.

## What passes

The macOS CI commands of these 24 projects, unchanged, pass three times in a row on a clean install of this tree (8 vCPU Graviton host, three projects at a time; pi alone). A few tests that wait a fixed time for something (file events in pi) can fail when the host is busy with other work.

| project and commit | command |
|---|---|
| prettier/prettier 40a555ae90 | `yarn test` |
| github/spec-kit 571736d35d | `uv run pytest -n auto -q` |
| sherlock-project/sherlock d6e51463ba | `tox -e offline` |
| Panniantong/Agent-Reach 6b0b283ef9 | `pytest -q` |
| addyosmani/agent-skills abeb209c43 | the two hook scripts and node --test |
| cloudflare/security-audit-skill ff8913ca90 | `node --test` |
| earendil-works/pi 6549fef836 | `npm run build, ./test.sh` |
| sveltejs/svelte 1665a76df1 | `pnpm playwright install chromium, pnpm test` |
| gin-gonic/gin 83c3daf634 | `make test` |
| caddyserver/caddy 78f43c87ec | `go build, caddy start and stop, go test -short -race ./...` |
| nektos/act 9ae6f10002 | `gotestsum, TestRunEventHostEnvironment` |
| junegunn/fzf f344eab223 | `make test` |
| syncthing/syncthing 522e017118 | `go run build.go test` |
| mybatis/mybatis-3 b5f9844693 | `./mvnw test` |
| iBotPeaches/Apktool 66aaa13255 | ./gradlew build shadowJar proguard (JDK 17) |
| jellyfin/jellyfin d812dd316f | dotnet test Jellyfin.slnx (.NET 11) |
| rbenv/rbenv 305403b95d | test/run (bats) |
| Bash-it/bash-it ffdadfe47e | test/run (bats) |
| alacritty/alacritty 407c3980a8 | `cargo test` |
| rtk-ai/rtk 71ee889475 | `cargo test --all` |
| BurntSushi/ripgrep 496a9db8af | `cargo test --workspace` |
| redis/redis 3e14ddad96 | `make BUILD_TLS=yes` |
| jqlang/jq 84882169b9 | `autoreconf, configure, make check` |
| nlohmann/json e6074a6306 | `cmake, ctest` |

Compilers, Node, Go, Python, Java, Rust, .NET and Homebrew packages are the usual open source macOS arm64 downloads; Darling brings none of them.
`/usr/libexec/darling/clt-tools <bin folder>...` links an installed clang, git, make and swiftc into the command line tools folder, so that `xcrun` finds them.

## Swift and Xcode

Swift packages that use only Foundation mostly work, with SwiftPM's sandbox on. Most packages that use AppKit or SwiftUI stop at a declaration that Darling does not have.

- Of 54 `swift build` and `swift test` jobs of real projects, 12 passed with the frameworks of this branch and 13 with those of `arm64-ci-swift`.
- Of 12 real Xcode projects (Rectangle, stats, Mos, FineTune, MonitorControl, Thaw, Sparkle, GitUp, transmission, Amethyst, NetNewsWire, IGListKit) none passes. `xcodebuild` builds, tests and archives a small demo project.
- Not there: the iOS simulator, notarization, Metal shader compilation, `xcodebuild analyze`.

The branch `arm64-ci-swift` is this branch plus 48 commits for the Swift view of CoreGraphics, Foundation, AppKit and SwiftUI. It changes the SDK that everything is compiled against and is less tested: 22 of the 24 projects (not pi and Apktool) were run once on it and passed.

## Tests that fail

None of the 24 projects above. Of the other tests we ran on this tree or the one before it:

- x86-64 Go programs: `cloudflared --version` works 4 times of 10, `rclone version` and a Go "hello" 0 of 10 (a panic in the Go runtime, the same with the unchanged Darling). C, Swift, bash and Node for x86-64 pass.
- WKWebView: the test that loads a page, with the component `webkit`; see below.
- 41 of 54 SwiftPM jobs and all 12 Xcode projects; see above.
- Alamofire: 13 of 889 tests (server trust is not offered to the program, one brotli test).
- One check of the socket list test (`net.inet.tcp.pcblist_n`): a listener on an IPv4-mapped IPv6 address is not listed as IPv6.
- `import Carbon.HIToolbox` from Swift: the module is only in `arm64-ci-swift`.
- 6 cases of the PKCS 12 import test.

The changes came with about 280 small tests. Their last full run was on an earlier tree: 250 passed, and the rest needed a display or a program the host did not have, expected something a later change altered on purpose, or were real. The real ones were fixed and most of them run again on this tree; those left are in the list above.

## What is not done

- Only arm64 hosts with a 4 KB page kernel were tried. i386 programs are not built.
- x86-64 programs run through FEX and are less stable: Go programs often panic, as they do with the unchanged Darling.
- A universal program started by an x86-64 one runs as arm64, where macOS keeps x86-64: `arch -x86_64 bash -c 'uname -m'` prints arm64. `arch -x86_64 uname -m` prints x86_64, and programs that are only x86-64 are not affected.
- Users inside the guest look and behave as on macOS (owners, modes, sudo, password checks), but they are not kept apart for security: every program runs as the host user that started Darling and can become root in the guest. Isolate jobs from each other on the host.
- AES, CAST, Blowfish, RC2 and RSA operations with a private key are not constant time: another program on the same machine could learn a key from their timing. Signing on elliptic curves is written to be constant time, but nobody outside has checked it. Don't use this build with keys that matter.
- An x86-64 program that makes a system call itself (the `syscall` instruction with a macOS number) instead of calling libSystem gets the error of an unknown call. For arm64 programs (`svc #0x80`) this works.
- Each thread that ends leaves its signal stack behind (two memory regions, until the program ends). A program that starts and ends very many threads grows by that.
- darlingserver can run out of memory. Seen once in about a day of jobs, on an earlier build: it went from normal (under 250 MB) to 27 GB, probably within half a minute, and the kernel killed it, which ends every program inside Darling. It happened with the tests of folly, the Chrome tests of dioxus and the updater tests of lapce side by side. The cause is not known, and repeating the same jobs twice did not bring it back. Start Darling fresh for each job, or watch darlingserver's memory and restart it above 2 GB.
- Each program that ends in a sandbox (`sandbox-exec`, SwiftPM) leaves one dead helper process on the host, because darlingserver never waits for it: about 1,600 after 90 minutes of jobs. Restarting Darling clears them.
- No Metal device is offered on a host without a GPU; set DARLING_METAL_SOFTWARE_DEVICE=1 to get the software one.
- WKWebView shows no pages. The default build has no engine for it; built with the component `webkit` (`-DCOMPONENTS="stock;webkit"`) the engine compiles and links, but its web content process did not start in our test.
- Nothing here was compared with a real Mac.
- A program that needs a display needs an X server or a Wayland compositor on the host (`Xvfb :99` is enough) and DISPLAY set when Darling starts.
- `networksetup -getinfo` prints "IPv4 Address:" where macOS prints "IP address:".
