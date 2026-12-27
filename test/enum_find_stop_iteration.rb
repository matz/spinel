# A StopIteration that the block or the source raises is not the end of a find, take_while or include? walk
def t(n)
  r = yield
  puts "#{n}: #{r.inspect}"
rescue => e
  puts "#{n}: #{e.class}: #{e.message}"
end
def src = Enumerator.new { |y| y << 1; y << 2; y << 3; :done }
def bad = Enumerator.new { |y| y << 1; raise StopIteration, "from the source" }
def ended = [].each.next
class Eqq
  def ===(o) = raise(StopIteration, "from ===")
end
t("find") { src.find { ended } }
t("take_while") { src.take_while { |x| x < 2 || ended } }
t("find raise") { src.find { raise StopIteration, "mine" } }
t("loop") { loop { src.find { ended } }; :out }
t("any?") { src.any?(Eqq.new) }
t("source find") { bad.find { |x| x == 2 } }
t("source take_while") { bad.take_while { true } }
t("source include?") { bad.include?(5) }
t("end") { [src.find { false }, src.take_while { true }, src.include?(9), src.all?, src.one?] }
t("array") { [[1, 2].each.find { false }, [1, 2].each_slice(2).take_while { true }] }
t("step") { [1.step(5, 2).find { false }, 1.step(5, 2).take_while { true }] }
t("derived") { [src.with_index.find { false }, src.each_slice(2).take_while { true }] }
# Kernel#loop rescues it
t("loop find") { loop.find { ended } }
t("loop take_while") { loop.with_index.take_while { |_, i| i < 2 ? true : ended } }

# Kernel#loop rescues it behind the Enumerators that pass its items on, too
p loop.each_cons(2).find { raise StopIteration, "done" }
p loop.each_entry.find { raise StopIteration, "done" }
p loop.each_cons(2).take_while { raise StopIteration, "done" }
p loop.each_entry.with_index.each_cons(2).find { raise StopIteration, "done" }
# ... but each_slice yields the group it holds again, after the loop
begin
  loop.each_slice(2).find { raise StopIteration, "done" }
rescue StopIteration => e
  p e.message
end
begin
  [1, 2, 3].each.each_cons(2).find { raise StopIteration, "done" }
rescue StopIteration => e
  p e.message
end
p loop.to_enum.find { raise StopIteration, "done" }

# A generator gets the block's StopIteration where it yielded, and can rescue it
def looped = Enumerator.new { |y| loop { y << 1 } }
def rescues
  Enumerator.new do |y|
    begin
      y << 1
    rescue StopIteration => e
      puts "rescued #{e.message}"
    end
    y << 2
    y << 3
  end
end
def turns
  Enumerator.new do |y|
    y << 1
  rescue StopIteration
    raise ArgumentError, "turned"
  end
end
t("in a loop") { looped.find { ended } }
t("in a loop, take_while") { n = 0; looped.take_while { (n += 1) < 3 || ended } }
t("to_enum") { looped.to_enum.find { ended } }
t("with_index") { looped.with_index.find { ended } }
t("each_slice") { looped.each_slice(2).find { ended } }
t("goes on") { rescues.find { |x| x == 1 ? raise(StopIteration, "one") : x == 3 } }
t("goes on, take_while") { rescues.take_while { |x| x == 1 ? raise(StopIteration, "one") : true } }
t("again") { rescues.find { |x| raise StopIteration, "at #{x}" } }
t("turned") { turns.find { ended } }
# ... behind the blockless walks and the Enumerators that pass its items on, too
def past_one(e) = e.find { |x, _| x == 1 ? raise(StopIteration, "one") : x == 3 }
t("map") { past_one(rescues.map) }
t("each_entry") { past_one(rescues.each_entry) }
t("find.find") { past_one(rescues.find) }
t("find_index") { past_one(rescues.find_index) }
t("with_index.find") { past_one(rescues.with_index) }
t("map.with_index") { past_one(rescues.map.with_index) }
t("loop.map") { loop.map.find { ended } }
t("loop.find") { loop.find.find { ended } }
t("each_entry.take_while") { rescues.each_entry.take_while { |x| x == 1 ? raise(StopIteration, "one") : true } }
