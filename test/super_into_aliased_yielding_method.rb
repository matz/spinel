# `super` reaching a yielding method by an alias of it, where the caller runs
# as a proc form: a Method object, a block's body, send, public_send.
class Base
  def me = block_given? ? yield : 1
  alias al me
  alias al2 al
  alias_method :am, :me
end

class One < Base
  def al = super
  def al2 = super
  def am = super
end

class Two < One
  def al = super
end

p One.new.al, One.new.al { 2 }
p One.new.method(:al).call, One.new.method(:al).call { 3 }
p One.new.method(:al2).call, One.new.method(:am).call
p [One.new, Base.new].map { |z| z.al }
p [One.new, Base.new].map { |z| z.al { 4 } }
p One.new.send(:al), One.new.public_send(:al2), One.new.send(:am) { 5 }
p Two.new.method(:al).call, [Two.new].map { |z| z.al { 6 } }

module Named
  def name_of = block_given? ? yield : "m"
  alias nick name_of
end

class Holder
  include Named
  def nick = super
end

p Holder.new.method(:nick).call, [Holder.new].map { |h| h.nick { "n" } }

# the alias keeps the method it named, below a class that redefines it
class Redefined < Base
  def me = :own
end

class Below < Redefined
  def al = super
end

p Below.new.method(:al).call, Below.new.al { 7 }
