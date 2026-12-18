# -*- coding: us-ascii -*-
# From CRuby 4.0 (erb 6.0.7), under the Ruby license or BSD-2-Clause.
# Changed: the documentation comments are taken out, and this file loads
# before the package of spinel, which renders only `<%= name %>` (a
# compiled program has no eval; Fluxpinel can eval).
# erb/compiler.rb, erb/def_method.rb and erb/version.rb are copies of
# CRuby's files.
#
# Copyright (c) 1999-2000,2002,2003 Masatoshi SEKI
#
# You can redistribute it and/or modify it under the same terms as Ruby.
# frozen_string_literal: true

require 'erb/version'
require 'erb/compiler'
require 'erb/def_method'
require 'erb/util'

class ERB
  def self.version
    VERSION
  end

  def initialize(str, trim_mode: nil, eoutvar: '_erbout')
    compiler = make_compiler(trim_mode)
    set_eoutvar(compiler, eoutvar)
    @src, @encoding, @frozen_string = *compiler.compile(str)
    @src.freeze
    @filename = nil
    @lineno = 0
    @_init = self.class.singleton_class
  end

  def make_compiler(trim_mode)
    ERB::Compiler.new(trim_mode)
  end

  attr_reader :src

  attr_reader :encoding

  attr_accessor :filename

  attr_accessor :lineno

  def location=((filename, lineno))
    @filename = filename
    @lineno = lineno if lineno
  end

  def set_eoutvar(compiler, eoutvar = '_erbout')
    compiler.put_cmd = "#{eoutvar}.<<"
    compiler.insert_cmd = "#{eoutvar}.<<"
    compiler.pre_cmd = ["#{eoutvar} = +''"]
    compiler.post_cmd = [eoutvar]
  end

  def run(b=new_toplevel)
    print self.result(b)
  end

  def result(b=new_toplevel)
    unless initialized_by_new?
      raise ArgumentError, "not initialized"
    end
    eval(@src, b, (@filename || '(erb)'), @lineno)
  end

  def result_with_hash(hash)
    b = new_toplevel(hash.keys)
    hash.each_pair do |key, value|
      b.local_variable_set(key, value)
    end
    result(b)
  end

  def new_toplevel(vars = nil)
    b = TOPLEVEL_BINDING
    if vars
      vars = vars.select {|v| b.local_variable_defined?(v)}
      unless vars.empty?
        return b.dup.eval("tap {|;#{vars.join(',')}| break binding}")
      end
    end
    b.dup
  end
  private :new_toplevel

  def initialized_by_new? # :nodoc:
    self.class.singleton_class.equal? @_init
  end
  private :initialized_by_new?

  def def_method(mod, methodname, fname='(ERB)')
    unless initialized_by_new?
      raise ArgumentError, "not initialized"
    end
    src = self.src.sub(/^(?!#|$)/) {"def #{methodname}\n"} << "\nend\n"
    mod.module_eval do
      eval(src, binding, fname, -1)
    end
  end

  def def_module(methodname='erb')
    mod = Module.new
    def_method(mod, methodname, @filename || '(ERB)')
    mod
  end

  def def_class(superklass=Object, methodname='result')
    cls = Class.new(superklass)
    def_method(cls, methodname, @filename || '(ERB)')
    cls
  end
end
