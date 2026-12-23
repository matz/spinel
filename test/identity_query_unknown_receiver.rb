# An identity query (equal?, object_id, frozen?) on a receiver that may be any
# class: the builtin's hands its operands to no other method, and a class's own
# still takes its argument, whose methods it calls.
class Tag
  attr_reader :name

  def initialize(name) = @name = name
  def ==(other) = other.is_a?(Tag) && other.name == name
end

class Loose
  def equal?(other) = other.name == "loose"
  def object_id = "own id"
  def frozen? = "own frozen"
end

class Hook < BasicObject
  def method_missing(name, *args) = [name, args.map { |a| a.name }]
  def respond_to_missing?(name, all = false) = true
end

def receiver_of
  yield
rescue NoMethodError => e
  e.receiver
end

tag = Tag.new("tag")
loose = Loose.new
got = receiver_of { tag.missing }
p got.equal?(tag), got.equal?(Tag.new("tag")), got == Tag.new("tag")
p got.object_id == tag.object_id, got.frozen?, tag.freeze.frozen?
own = receiver_of { loose.missing }
p own.equal?(Tag.new("loose")), own.equal?(tag), own.object_id, own.frozen?
hook = Hook.new
p hook.equal?(tag), hook.equal?(hook), hook.other(tag)
rows = [[tag], [Tag.new("b")]]
p rows.map { |r| receiver_of { r.missing }.equal?(r) }
p rows.flatten.map(&:name)
