# A Random method added by a later reopening, called ahead of it with a splat,
# keywords, or keyword splat beside a block operand, evaluates the receiver,
# arguments, and block operand in CRuby order and raises NoMethodError.
def blk_nil = (puts(:blk_nil); nil)
def blk_proc = (puts(:blk_proc); proc {})
def blk_union = (puts(:blk_union); ARGV.empty? ? nil : proc {})
def blk_bad = (puts(:blk_bad); ARGV.empty? ? "bad" : nil)
def blk_bad_poly = (puts(:blk_bad_poly); ARGV.empty? ? 1 : proc {})

class ToProcObj
  def to_proc
    puts :to_proc
    proc {}
  end
end

pr = proc {}
tp = ToProcObj.new
arr = ARGV.empty? ? [2, 3] : [9]
h = { m: 5 }
empty_h = ARGV.empty? ? {} : { z: 1 }
bad_local = ARGV.empty? ? "bad" : nil
x = Random.new(1)

begin
  x.two(**(puts(:kw1); { k: 4 }), &pr)
rescue NoMethodError => e
  puts "#{e.message} | #{e.args.inspect} | #{e.receiver.equal?(x)}"
end

begin
  x.two(**(puts(:kw2); { k: 4 }), &blk_nil)
rescue NoMethodError => e
  puts "#{e.message} | #{e.args.inspect}"
end

begin
  x.two(**(puts(:kw3); { k: 4 }), &blk_proc)
rescue NoMethodError => e
  puts "#{e.message} | #{e.args.inspect}"
end

begin
  x.two(**(puts(:kw4); { k: 4 }), &blk_union)
rescue NoMethodError => e
  puts "#{e.message} | #{e.args.inspect}"
end

begin
  x.two(k: (puts(:k5); 1), &pr)
rescue NoMethodError => e
  puts "#{e.message} | #{e.args.inspect}"
end

begin
  x.two(*(puts(:sp6); arr), &pr)
rescue NoMethodError => e
  puts "#{e.message} | #{e.args.inspect}"
end

begin
  (puts(:recv7); x).two((puts(:pos7); 1), *(puts(:sp7); arr), k: (puts(:k7); 4), **(puts(:kw7); h), &tp)
rescue NoMethodError => e
  puts "#{e.message} | #{e.args.inspect} | #{e.receiver.equal?(x)}"
end

begin
  x.two(**(puts(:empty8); empty_h), &pr)
rescue NoMethodError => e
  puts "#{e.message} | #{e.args.inspect}"
end

begin
  x.two(**(puts(:kw9); { k: 4 }), &blk_bad)
rescue TypeError
  puts :type_error_9
end

begin
  x.two(**(puts(:kw9b); { k: 4 }), &blk_bad_poly)
rescue TypeError
  puts :type_error_9b
end

begin
  x.two(k: (puts(:k10); 1), &bad_local)
rescue TypeError
  puts :type_error_10
end

begin
  p(x.three(**(puts(:kw11); { k: 4 }), &blk_proc) + 1)
rescue NoMethodError => e
  puts "#{e.message} | #{e.args.inspect}"
end

class Random
  def two(*a, **k) = [a, k]
  def three(*a, **k) = 42
end

p x.two(1, *arr, k: 4, **h)
p x.three(k: 2)
