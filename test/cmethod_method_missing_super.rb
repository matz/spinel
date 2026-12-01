class Hold
  def self.method_missing(n, *a)
    n == :ok ? :yes : super
  end
end

class Sub < Hold
end

class Child < Hold
  def self.method_missing(n, *a)
    n == :c ? :child : super
  end
end

module Mod
  def self.method_missing(n, *a)
    n == :ok ? :yes : super
  end
end

class Own
  class << self
    def method_missing(n, *a)
      n == :a ? 42 : super
    end
  end
end

class CustomStr
  def self.to_s
    "CUSTOM_TO_S"
  end

  def self.method_missing(n, *a)
    super
  end
end

class ExArgs
  def self.method_missing(n, *a)
    n == :ok ? 1 : super(:renamed, *a)
  end
end

module Ext
  def method_missing(n, *a)
    n == :ext ? :ext_ok : super
  end
end

class Target
  extend Ext
end

class SubTarget < Target
end

class Blank < BasicObject
  def self.method_missing(n, *a)
    super
  end
end

p [
  Hold.method_missing(:ok),
  Sub.method_missing(:ok),
  Child.method_missing(:c),
  Child.method_missing(:ok),
  Mod.method_missing(:ok),
  Own.method_missing(:a),
  ExArgs.method_missing(:ok),
  Target.method_missing(:ext),
  SubTarget.method_missing(:ext),
]

[
  [:hold_nope, -> { Hold.method_missing(:nope, 1, 2) }],
  [:sub_nope, -> { Sub.method_missing(:nope) }],
  [:child_nope, -> { Child.method_missing(:nope) }],
  [:mod_nope, -> { Mod.method_missing(:nope) }],
  [:own_nope, -> { Own.method_missing(:b) }],
  [:custom_nope, -> { CustomStr.method_missing(:nope) }],
  [:exargs_nope, -> { ExArgs.method_missing(:nope, 7) }],
  [:target_nope, -> { Target.method_missing(:nope) }],
  [:subtarget_nope, -> { SubTarget.method_missing(:nope) }],
  [:blank_nope, -> { Blank.method_missing(:nope) }],
  [:bad_sym, -> { Hold.method_missing(123) }],
].each do |tag, fn|
  begin
    fn.call
  rescue Exception => e
    puts "#{tag}: #{e.class} | #{e.message.inspect} | name=#{e.respond_to?(:name) ? e.name.inspect : "-"} | args=#{e.respond_to?(:args) ? e.args.inspect : "-"} | recv=#{e.respond_to?(:receiver) ? e.receiver.inspect : "-"}"
  end
end
