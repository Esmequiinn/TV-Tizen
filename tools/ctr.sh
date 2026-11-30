: "${TV_CTR:=docker}"
ctr_run() { "$TV_CTR" run "$@"; }
ctr_build() { "$TV_CTR" build "$@"; }
ctr_image_exists() { "$TV_CTR" image inspect "$1" >/dev/null 2>&1; }
