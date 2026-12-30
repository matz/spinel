# `super` in a method_missing that takes the name in its rest (`*args`), in an optional parameter, or hands it on in a
# splat: the calls it answers are answered, and the others raise BasicObject's error, as with a `name` parameter.
def try
  p yield
rescue NoMethodError => e
  puts "#{e.message} #{e.name.inspect} #{e.args.inspect}"
rescue NameError, ArgumentError => e
  puts "#{e.class}: #{e.message}"
end

class Bare
  def method_missing(*args)
    args.first == :shown ? args : super
  end

  def respond_to_missing?(*) = true
  def variable = helper

  private def hidden = 1
end

class Explicit
  def method_missing(*args, **opts, &block)
    return [args, opts, block&.call] if args[0] == :shown
    super(*args, **opts, &block)
  end

  def respond_to_missing?(*) = true
end

class Optional
  def method_missing(name = nil, *args)
    name == :shown ? args : super
  end

  def respond_to_missing?(*) = true
end

class Trailing
  def method_missing(*args, last)
    args.first == :shown ? last : super
  end

  def respond_to_missing?(*) = true
end

class Changed
  def method_missing(*args)
    return args if args[0] == :shown
    args[0] = :other
    super
  end

  def respond_to_missing?(*) = true
end

class Listed
  def method_missing(name, *args)
    all = [name, *args]
    name == :shown ? all : super(*all, :more)
  end

  def respond_to_missing?(*) = true
end

module Answers
  def method_missing(*args) = args[0] == :shown ? :module : super
  def respond_to_missing?(*) = true
end

class Included
  include Answers
end

class Below < Included
  def method_missing(*args) = args[0] == :own ? :below : super
end

class OnClass
  def self.method_missing(*args) = args[0] == :shown ? :class : super
  def self.respond_to_missing?(*) = true
end

b = Bare.new
try { b.shown(1) }
try { b.other }
try { b.other(1, k: 2) }
try { b.hidden }
try { b.variable }
try { b.method_missing }
try { b.method_missing("text") }
try { b.level = 3 }
try { b + 1 }

e = Explicit.new
try { e.shown(1, k: 2) { 3 } }
try { e.other(1, k: 2) { 3 } }
try { e.other }

o = Optional.new
try { o.shown(1) }
try { o.other(1) }
try { o.method_missing }

t = Trailing.new
try { t.shown(1) }
try { t.other(1) }
try { t.other }

c = Changed.new
try { c.shown }
try { c.named(1) }

l = Listed.new
try { l.shown(1) }
try { l.other(1) }

try { Included.new.shown }
try { Included.new.other(1) }
try { Below.new.own }
try { Below.new.shown }
try { Below.new.other(1) }
try { OnClass.shown }
try { OnClass.other(1) }
