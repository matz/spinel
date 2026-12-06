# spinel: gc-stress
# A method that makes a closure's cell on entry holds every parameter
# first. A default a dispatch fills in (`out = []`) reaches the method held
# by nothing else, and the cell of an earlier parameter is made before the
# method has looked at it.
class Lister
  # the cell of `seen` is made on entry (the rescue), ahead of `out`
  def gather(e, seen, out = [])
    begin
      add = proc { |x| seen << x; out << x }
      e.each { |x| add.call(x) if x.is_a?(Integer) }
    rescue ArgumentError
      out << :bad
    end
    out
  end

  # a Proc's cell is made on entry, ahead of `out`
  def call_proc(e, pr, out = [])
    run = proc { |x| out << pr.call(x) }
    e.each { |x| run.call(x) }
    out
  end

  # and ahead of a parameter no closure captures
  def plain(e, pr, out = [])
    run = proc { |x| pr.call(x) }
    e.each { |x| out << run.call(x) }
    out
  end

  def text(e, pr, out = +"")
    run = proc { |x| out << pr.call(x) }
    e.each { |x| run.call(x) }
    out
  end

  # the block's cell, ahead of `out`
  def each_with(e, out = [], &blk)
    run = proc { |x| out << blk.call(x) }
    e.each { |x| run.call(x) }
    out
  end

  # the only parameter that is a default: its own cell
  def own(e, out = [])
    begin
      add = proc { |x| out << x }
      e.each { |x| add.call(x) if x.is_a?(Integer) }
    rescue ArgumentError
      out << :bad
    end
    out
  end
end

class Other
  def gather(e, seen, out = []) = out
  def call_proc(e, pr, out = []) = out
  def plain(e, pr, out = []) = out
  def text(e, pr, out = +"") = out
  def each_with(e, out = [], &blk) = out
  def own(e, out = []) = out
end

def fill(junk, i)
  junk << [i, i.to_s, [i]]
  junk.shift if junk.length > 8
end

ws = [Lister.new, Other.new, Lister.new]
junk = []
bad = []
pr = proc { |x| x.to_s }
seen = []
60.times do |i|
  w = ws[i % 3]
  other = i % 3 == 1
  fill(junk, i)
  r = w.gather([i, :a], seen)
  fill(junk, i)
  bad << [:gather, i] unless r == (other ? [] : [i])
  r = w.call_proc([i], pr)
  fill(junk, i)
  bad << [:call_proc, i] unless r == (other ? [] : [i.to_s])
  r = w.plain([i], pr)
  fill(junk, i)
  bad << [:plain, i] unless r == (other ? [] : [i.to_s])
  t = w.text([i], pr)
  fill(junk, i)
  bad << [:text, i] unless t == (other ? "" : i.to_s)
  r = w.each_with([i]) { |x| x.to_s }
  fill(junk, i)
  bad << [:each_with, i] unless r == (other ? [] : [i.to_s])
  r = w.own([:a, "b"])
  fill(junk, i)
  bad << [:own, i] unless r.empty?
end
p bad
p seen.size
w = ws[0]
p w.gather([1, :a, 2], seen)
p w.call_proc([1, 2], pr)
p w.plain([1, 2], pr)
p w.text([1, 2], pr)
p w.each_with([1, 2]) { |x| x * 2 }
p w.own([1, :a, 2])
