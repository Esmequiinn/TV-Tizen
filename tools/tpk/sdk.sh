TPK_PLATFORM=linux/arm/v5
TPK_IMAGE=tv-tpk-sdk
TPK_DOCKERFILE=tools/tpk/Dockerfile

tpk_sdk() {
  ctr_image_exists "$TPK_IMAGE" || ctr_build --platform "$TPK_PLATFORM" -t "$TPK_IMAGE" -f "$TPK_DOCKERFILE" tools/tpk/
}
