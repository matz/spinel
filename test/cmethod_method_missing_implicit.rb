# A call of a class method no class defines reaches the class's own
# method_missing, as CRuby's does: `def self.method_missing` and one in a
# `class << self`, on the class itself, a subclass and a module, with
# arguments, keywords and a block, and its super raises CRuby's NoMethodError.
class Ctx
  def restricted_mode? = true
  def get_var(name, default = nil) = "var:#{name}:#{default.inspect}"
  def with_opts(a, mode: :plain) = "opts:#{a}:#{mode}"
  def each_two = [yield(1), yield(2)]
end

class Builtins
  def self.context = (@context ||= Ctx.new)
  def self.own = :own

  def self.method_missing(name, *args, **kwargs, &block)
    ctx = context
    if ctx.respond_to?(name)
      kwargs.empty? ? ctx.send(name, *args, &block) : ctx.send(name, *args, **kwargs, &block)
    else
      super
    end
  end
end

class Sub < Builtins
end

class Own
  class << self
    def method_missing(name, *args)
      name == :a ? [:a, args] : super
    end
  end
end

module Mod
  def self.method_missing(name, *args)
    "mod:#{name}:#{args.size}"
  end
end

p Builtins.own
p Builtins.restricted_mode?
p Builtins.get_var("HOME")
p Builtins.get_var("X", 3)
p Builtins.with_opts(1, mode: :fancy)
p Builtins.each_two { |x| x * 10 }
p Sub.restricted_mode?
p Own.a(1, 2)
p Mod.anything(1, 2, 3)

[
  [:builtins, -> { Builtins.nope }],
  [:sub, -> { Sub.nope(1) }],
  [:own, -> { Own.b }],
].each do |tag, fn|
  begin
    fn.call
  rescue NoMethodError => e
    puts "#{tag}: #{e.message} | #{e.name.inspect} | #{e.args.inspect} | #{e.receiver.inspect}"
  end
end

# a class-side accessor is no def, and still answers before the hook, on the
# class and on one below it
class Keep
  class << self
    attr_reader :token
    attr_accessor :level
  end
  @token = 7
  def self.method_missing(name, *args) = [:hook, name]
end
class KeepSub < Keep
end
Keep.level = 3
p [Keep.token, Keep.level, KeepSub.token, Keep.other]

# a module has no new: the hook takes it, where Module's own methods stay its
module Maker
  def self.method_missing(name, *args) = [:made, name, args]
end
p Maker.new
p Maker.new(1)
p Maker.name

# a class-side writer alone leaves the reader's name to the hook
class WriteOnly
  class << self
    attr_writer :token
  end
  @token = 7
  def self.method_missing(name, *args) = [:hook, name, args]
end
WriteOnly.token = 1
p WriteOnly.token

# BasicObject's and Kernel's methods are every class's and module's, not the hook's
p [Keep.__id__.is_a?(Integer), Maker.__id__.is_a?(Integer), Keep.equal?(Keep), Maker.instance_of?(Module)]

# A Struct or Data class's own generated class methods (members, keyword_init?,
# new) stay the record's beside a class-side hook; a name it has not reaches the hook.
Rec = Struct.new(:x) do
  def self.method_missing(name, *args) = [:hook, name, args]
  def self.respond_to_missing?(name, priv = false) = true
end
p [Rec.members, Rec.keyword_init?, Rec.nope(1), Rec.new(3).x]
class RecSub < Struct.new(:a, :b)
  def self.method_missing(name, *args) = [:hook, name]
end
p [RecSub.members, RecSub.other]
Val = Data.define(:q) do
  def self.method_missing(name, *args) = [:hook, name]
end
p [Val.members, Val.zip, Val.new(q: 1).q]
