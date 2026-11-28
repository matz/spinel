# spinel: not-cruby -- the builtin FFI DSL, which CRuby has no module for
# The builtin FFI DSL (no `require "ffi"`, so the same whether or not the
# ffi package's object is built) reading the ffi gem's spellings: a `:pointer`
# return is the DSL's `:ptr` (its class FFI::Pointer, NULL answered as nil).
# The gem's spelling was kept as spelled, which no emitter knew, so a
# `:pointer` return came back as an Integer into a poly slot and the C did
# not build.
module LibC
  extend FFI::Library
  ffi_lib "c"
  attach_function :getenv, [:string], :pointer
  attach_function :my_len, :strlen, [:string], :ulong
end
ENV["SPINEL_FFI_DSL_SET"] = "1"
p LibC.getenv("SPINEL_FFI_DSL_SET").class
p LibC.getenv("SPINEL_FFI_DSL_UNSET_XYZ")
p LibC.my_len("hello")
v = LibC.getenv("SPINEL_FFI_DSL_SET")
p v.nil?
