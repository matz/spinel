# The package erb of spinel renders a template whose only Ruby code is
# `<%= name %>`: a compiled program has no eval. The interpreter has
# eval, so this file gives the methods that need it (the first kind of
# rule 3 of docs/guidelines/libraries.md).
#
# `result` and `result_with_hash` define the methods of the package
# again: the ones of the package raise for a tag with code, and no
# other name can give the result of CRuby.

require "erb/compiler"

class ERB
  # The encoding that a magic comment in the template gives
  # (`<%# coding: NAME %>`), as the compiler answers it. It does not go
  # through src, which a subclass can override.
  def encoding
    make_compiler(@trim ? "-" : nil).compile(@input)[1]
  end

  def result(b = nil)
    eval(src, b || TOPLEVEL_BINDING.dup, @filename || "(erb)", @lineno)
  end

  def result_with_hash(hash)
    b = TOPLEVEL_BINDING.dup
    shadow = hash.keys.select { |key| b.local_variable_defined?(key) }
    b = b.eval("tap {|;#{shadow.join(',')}| break binding}") unless shadow.empty?
    hash.each_pair { |key, value| b.local_variable_set(key, value) }
    result(b)
  end

  def def_method(mod, methodname, fname = "(ERB)")
    text = src.sub(/^(?!#|$)/) { "def #{methodname}\n" } << "\nend\n"
    mod.module_eval { eval(text, binding, fname, -1) }
  end

  def def_module(methodname = "erb")
    mod = Module.new
    def_method(mod, methodname, @filename || "(ERB)")
    mod
  end

  def def_class(superklass = Object, methodname = "result")
    cls = Class.new(superklass)
    def_method(cls, methodname, @filename || "(ERB)")
    cls
  end

  # A class extends this module to define a method from a template: an
  # ERB object, or the name of a file.
  module DefMethod
    def def_erb_method(methodname, erb_or_fname)
      if erb_or_fname.kind_of?(String)
        ERB.new(File.read(erb_or_fname)).def_method(self, methodname, erb_or_fname)
      else
        erb_or_fname.def_method(self, methodname, erb_or_fname.filename || "(ERB)")
      end
    end
    module_function :def_erb_method
  end
end
