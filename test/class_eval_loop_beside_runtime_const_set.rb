# A loop of class_eval texts over class constants, beside a const_missing that registers a class
# under the name it is asked for.
module Syn
  V1 = Class.new
  module_function
  def for(n)
    v = "V#{n}"
    const_get(v)
  end
  def const_missing(name)
    return fallback(name) || raise(ArgumentError, name.to_s) if name =~ /\AV\d+\z/
    super
  end
  def fallback(name)
    return unless (k = pick(name))
    const_set(name, k)
    k
  end
  def pick(name) = constants.select { |c| c =~ /\AV\d+\z/ }.size > 0 && const_get(:V1)
end
module Expr
  class Base; end
  class A < Base; end
  class B < Base; end
  [A, B].each do |klass|
    klass.class_eval <<-RUBY, __FILE__, __LINE__ + 1
      def len
        Len.new(self, base: 1).to_s
      end
    RUBY
  end
  class Len
    def initialize(e, base:) = (@e = e; @base = base)
    def to_s = "#{@e.class}:#{@base}"
  end
end
p Expr::A.new.len, Expr::B.new.len
p Syn.for(1) == Syn::V1, Syn.for(7) == Syn::V1, Syn.for(7).equal?(Syn.for(8)), Syn.constants.sort
begin
  Syn.const_get("Nope")
rescue NameError => e
  puts e.message
end
