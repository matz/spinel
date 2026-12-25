#!/bin/sh
# K modules that extend one Concern, each with a def in its included block, a
# class for each and one class that includes them all: the walk writes each
# block where its class includes the module. A pass that reads the program
# again for each hook grows as K^2.
K=${1:-10}
awk -v K="$K" 'BEGIN {
  print  "module Concern"
  print  "  def self.extended(base)"
  print  "    base.instance_variable_set(:@_dependencies, [])"
  print  "  end"
  print  "  def append_features(base)"
  print  "    if base.instance_variable_defined?(:@_dependencies)"
  print  "      base.instance_variable_get(:@_dependencies) << self"
  print  "      false"
  print  "    else"
  print  "      return false if base < self"
  print  "      @_dependencies.each { |dep| base.include(dep) }"
  print  "      super"
  print  "      base.extend const_get(:ClassMethods) if const_defined?(:ClassMethods)"
  print  "      base.class_eval(&@_included_block) if instance_variable_defined?(:@_included_block)"
  print  "    end"
  print  "  end"
  print  "  def included(base = nil, &block)"
  print  "    if base.nil?"
  print  "      @_included_block = block"
  print  "    else"
  print  "      super"
  print  "    end"
  print  "  end"
  print  "end"
  for (i = 0; i < K; i++) {
    printf "module M%d\n  extend Concern\n  included do\n    def hk%d = %d\n  end\nend\n", i, i, i
    printf "class K%d\n  include M%d\nend\np K%d.new.hk%d\n", i, i, i, i
  }
  print  "class All"
  for (i = 0; i < K; i++) printf "  include M%d\n", i
  print  "end"
  printf "p All.new.hk0 + All.new.hk%d\n", K - 1
}'
