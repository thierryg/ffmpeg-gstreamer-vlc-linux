# Functions for the tests of chapter 44: builds one language, then PROG[name] gives its command.
S=$PWD/examples/cookbook/media; T=$(mktemp -d); rc=0
export GOPATH=$T/go GOCACHE=$T/gocache GOFLAGS=-mod=mod CARGO_TARGET_DIR=$T/target
ok() { if [ "$1" = 0 ]; then echo "PASS $2"; else echo "FAIL $2"; rc=1; fi; }
build() { # LANGUAGE PROGRAM...
    local l=$1 p; shift
    case $l in
        c|cpp) make -s -C "$S/$l" B="$T/$l" "${@/#/$T/$l/}";;
        go) cp -r "$S/go" "$T/gosrc"      # go-astiav needs FFmpeg 8 or later: the second one of the image
            (export PKG_CONFIG_PATH=/opt/ffmpeg9/lib/pkgconfig CGO_LDFLAGS=-Wl,-rpath,/opt/ffmpeg9/lib; cd "$T/gosrc" && go mod tidy 2>&1 | grep -E 'error|missing'
            mkdir -p "$T/gobin"; go build -p 4 -o "$T/gobin/" "${@/#/./}");;
        rust) cp -r "$S/rust" "$T/rustsrc"; local crate=ff; [[ $* = *record* || $* = *frames* ]] && crate=gst
            (cd "$T/rustsrc/$crate" && cargo build -q --release -j4);;
        python) python3 -m venv --system-site-packages "$T/v" && "$T/v/bin/pip" -q install av numpy;;
        node) cp -r "$S/nodejs" "$T/node"
            [[ $* = *record* || $* = *frames* ]] && (cd "$T/node" && npm install --silent --no-fund --no-audit); true;;
    esac
}
command_of() { # LANGUAGE PROGRAM
    case $1 in
        c|cpp) echo "$T/$1/$2";; go) echo "$T/gobin/$2";; rust) echo "$T/target/release/$2";;
        python) echo "$T/v/bin/python $S/python/$2.py";; node) echo "node $T/node/$2.mjs";;
    esac
}
