# self in a block instance_eval runs is the object it is given, not the
# class whose class method the block is written in: the send may run the
# macro, after the calls of the method it replaces.
class Base
  def self.limit(n)
    define_method(:limit) { n }
  end
  def limit = 1
end
class Small < Base
  limit 3
end
class Host
  def self.on(k, name, v) = k.instance_eval { send(name, v) }
end
class Tiny < Base; end
p Tiny.new.limit
Host.on(Tiny, :limit, 9)
p Base.new.limit, Small.new.limit, Tiny.new.limit
