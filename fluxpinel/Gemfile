# The gems of CRuby that the tests of Fluxpinel read. `make gems` installs
# them. The build needs no gem: the libraries of --irb come from
# `make libs` (IRB_LIBS). Fluxpinel does not run under Bundler: make and
# the tests call ruby with no `bundle exec`.

source "https://rubygems.org"

# test/m3/ffi_gem.rb compares with the ffi gem under CRuby.
gem "ffi"

# test/irb.rb runs the IRB of CRuby with the prism of this version: the
# version of the prism of spinel (PRISM_VERSION of its Makefile), which
# Fluxpinel runs. IRB indents a line by what prism answers, and the prism
# that comes with CRuby can be another version. Change it with the prism
# of spinel; test/irb.rb stops when the two differ.
gem "prism", "1.9.0"
