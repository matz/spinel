require_relative "frozencheck"
p FrozenCheck.check(+"a"), FrozenCheck.check([1])
["a".freeze, [1].freeze, :a, 1].each do |obj|
  begin
    FrozenCheck.check(obj)
  rescue FrozenError => e
    p e.message, e.receiver.equal?(obj)
  end
end
begin
  FrozenCheck.fail_object([1, 2])
rescue FrozenError => e
  p e.message, e.receiver
end
begin
  FrozenCheck.fail_name
rescue FrozenError => e
  p e.message
end
class Thing
  def inspect = "thing"
end
thing = Thing.new.freeze
begin
  FrozenCheck.check(thing)
rescue FrozenError => e
  p e.message, e.receiver.equal?(thing)
end
p FrozenCheck.io_check(STDOUT).equal?(STDOUT)
p FrozenCheck.io_check(+"abc")
begin
  FrozenCheck.io_check(thing)
rescue FrozenError => e
  p e.message, e.receiver.equal?(thing)
end
