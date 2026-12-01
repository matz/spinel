# fluxpinel.rb -- the calls of a program into Fluxpinel, for a program that
# the interpreter runs.
#
# A file of a native part does require "fluxpinel". In a binary of
# `xpin build`, spinel compiles the file with kernel/fluxpinel.rb, whose
# functions are C functions of Fluxpinel. The interpreter runs the same
# file with this one, so a native part runs with no build too.
#
# - Fluxpinel.load(path) runs a Ruby file at the top level and answers
#   the value of its last statement. Each call runs the file again.
# - Fluxpinel.eval(src) does the same for a String.
# - Fluxpinel.call(obj, name, args) calls the method name of obj with the
#   Array args, or with no argument for nil.
#
# Fluxpinel.session and Fluxpinel.feed are the console of a native
# program (src/console.c). The interpreter alone does not have them.

module Fluxpinel
  # A binary of `xpin build` has the functions already: a require of this
  # file from its interpreter does not replace them.
  unless respond_to?(:eval)
    # each load and eval has locals of its own, with main as self
    def self.fresh_binding
      TOPLEVEL_BINDING.eval("proc { binding }").call
    end

    def self.load(path)
      Kernel.eval(File.read(path), fresh_binding, path)
    end

    def self.eval(src)
      Kernel.eval(src, fresh_binding, "(eval)")
    end

    def self.call(obj, name, args)
      unless args.nil? || args.is_a?(Array)
        raise TypeError, "no implicit conversion of #{args.class} into Array"
      end
      obj.__send__(name, *(args || []))
    end

    def self.session
      raise NotImplementedError, "Fluxpinel.session needs a binary of xpin build"
    end

    def self.feed(_session, _line)
      raise NotImplementedError, "Fluxpinel.feed needs a binary of xpin build"
    end
  end
end
