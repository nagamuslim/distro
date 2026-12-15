# jq from the official upstream repo github.com/jqlang/jq (release tag). oniguruma (regex) is a git submodule, built in (static).
NAME=jq; VERSION=1.8.2; GIT_URL=https://github.com/jqlang/jq.git; GIT_TAG=jq-$VERSION
DEPENDS=""; LICENSE="MIT"; DESCRIPTION="jq $VERSION - command-line JSON processor"
CONFIGURE_ARGS=(--with-oniguruma=builtin --disable-docs --disable-maintainer-mode --enable-static --enable-all-static)
fetch() { [ -d "$SRC/.git" ] || git clone -q --depth 1 --branch "$GIT_TAG" --recurse-submodules --shallow-submodules "$GIT_URL" "$SRC"; git -C "$SRC" log -1 --format="source: $GIT_URL $GIT_TAG commit %H (%ci)"; git -C "$SRC" submodule status; }
post_install() { cd "$STAGE" && rm -rf usr/lib usr/include; }   # runtime apk only (jq is linked statically against libjq/oniguruma)
prepare() { cd "$SRC"; [ -f configure ] || autoreconf -fi; }
test_prepare() { cat > data.json <<'J'
{"users":[{"name":"Ana","age":31,"tags":["a","b"]},{"name":"Budi","age":27,"tags":[]},{"name":"Çelik 日本","age":45,"tags":["x"]}]}
J
}
TEST_DATA=(data.json=/tmp/in/data.json)
TEST_CMDS=(
 'jq --version'
 'jq -r ".users[] | select(.age > 30) | .name" /tmp/in/data.json | tee /tmp/o1 && [ "$(cat /tmp/o1 | wc -l)" = 2 ] && echo select-ok'
 'jq -c "[.users[].age] | {sum: add, max: max, n: length}" /tmp/in/data.json | tee /tmp/o2 && grep -q "\"sum\":103" /tmp/o2 && echo math-ok'
 'echo "{\"s\":\"foo-123-bar\"}" | jq -r ".s | capture(\"(?<n>[0-9]+)\") | .n" | tee /tmp/o3 && [ "$(cat /tmp/o3)" = 123 ] && echo regex-oniguruma-ok'
 'jq -r ".users[2].name | ascii_upcase, length" /tmp/in/data.json | tee /tmp/o4 && grep -q "ÇELIK" /tmp/o4 && echo utf8-ok'
 # exit statuses per the jq manual (measured in the guest): 5 = input/runtime error, 2 = usage error, 1 = -e with null/false
 'echo "{bad json" | jq . 2>/dev/null; R=$?; jq --badflag . </dev/null 2>/dev/null; U=$?; echo null | jq -e . >/dev/null; E=$?; echo "parse=$R usage=$U exit-status=$E"; [ $R = 5 ] && [ $U = 2 ] && [ $E = 1 ] && echo exit-codes-ok'
)
BUILD_DEPS=""  # kit libraries (recipe dir names) this build links against; CI rebuilds it only when one of them changes. "" = none
