# fluxpinel.rb -- the calls of an AOT program into Fluxpinel (docs/design.md,
# section 5).
#
# The program that spinel compiles as the kernel of the host build does
# require_relative of this file. Each function is a C function of Fluxpinel in
# the same TU (src/host.c), and a value crosses as it is (:any).
#
# - Fluxpinel.load(path) runs a Ruby file at the top level and answers the value
#   of its last statement. Each call runs the file again.
# - Fluxpinel.eval(src) does the same for a String.
# - Fluxpinel.call(obj, name, args) calls the method name of a value of Fluxpinel
#   with the Array args. The poly dispatch of AOT code does not know the
#   classes of Fluxpinel, so AOT code calls their methods through this.
# - Fluxpinel.defines?(obj, name) tells whether Fluxpinel runs the method
#   name of obj itself: a def or a define_method of code that Fluxpinel
#   ran, in a class other than Object. obj is an object of a class of the
#   kernel. A compiled send does not see such a method. `xpin compile --select`
#   asks it ahead of a send with a name of the run, and calls the method
#   with Fluxpinel.call.
# - Fluxpinel.constant(mod, name, value) gives the constant name of the
#   module mod to Fluxpinel, with its value. A constant of the kernel is a
#   C variable, and Fluxpinel reads none of them. `xpin compile --select`
#   adds the call after each assignment of a constant.
# - Fluxpinel.eval_with(recv, scope, src, names, values, path, line) runs
#   the String src as code at a place of the kernel. self is recv. The
#   String scope has the paths from the top level of the classes and
#   modules around the place, the outermost first ("A A::B", or "Object"):
#   the last one is the lexical class, and a constant of the code comes
#   from each of them. The code reads the locals of the place:
#   names is the Array of their names, and values the Array of their
#   values at the call (nil and nil for none). A write of such a local in
#   the code stays in the code. path and line name the place in a
#   backtrace. `xpin compile --select` writes the call for a place that
#   spinel does not compile.
# - Fluxpinel.eval_with_block(recv, scope, src, names, values, path, line,
#   block) does the same, and the code has the block: a Proc, or nil for
#   none. A yield of the code calls it.
# - Fluxpinel.session answers a new console session (src/console.c).
# - Fluxpinel.feed(session, line) adds a line to the session, and evaluates
#   the piece when it is complete. It answers the reply and the next prompt:
#   "=> value\nfx> ", "fx* " for more lines, or the exception. A local of a
#   piece stays for the next pieces, and `_` holds the last value. An exit
#   in a piece closes the session, and feed answers nil from then on.
#
# Fluxpinel starts after the top level of the kernel, or at the first of
# these calls when the top level or a class body of the kernel makes it.
# Under CRuby, fluxpinel_cruby.rb gives the same functions.

# load, eval, call, constant and eval_with answer `:runtime`: what the
# interpreter answers may be an object of the kernel's, which a call of the
# kernel on it reaches.

module Fluxpinel
  native_func :load, [:string], :runtime, "fx_api_load"
  native_func :eval, [:string], :runtime, "fx_api_eval"
  native_func :call, [:any, :string, :any], :runtime, "fx_api_call"
  native_func :defines?, [:any, :string], :bool, "fx_api_defines"
  native_func :constant, [:any, :string, :any], :runtime, "fx_api_constant"
  native_func :eval_with, [:any, :string, :string, :any, :any, :string, :any], :runtime, "fx_api_eval_with"
  native_func :eval_with_block, [:any, :string, :string, :any, :any, :string, :any, :any], :runtime, "fx_api_eval_with_block"
  native_func :session, [], :any, "fx_api_session"
  native_func :feed, [:any, :string], :string, "fx_api_feed"
end
