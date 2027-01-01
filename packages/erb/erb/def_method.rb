# `require "erb/def_method"` -- CRuby's file for ERB::DefMethod, which
# erb.rb of CRuby loads. ERB::DefMethod needs eval, so a compiled program
# does not have it: the interpreter of Fluxpinel defines it. This file
# loads erb.rb, so that the require by this name does not fail.
require "erb"
