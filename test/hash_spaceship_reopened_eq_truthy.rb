# Hash#<=> treats reopened Hash#== results by Ruby truthiness.
class Box; end

xs = [Box.new]
puts :cond_ok if xs && ENV && Process.times

p({x: 1} <=> {x: 1})
p({x: 1} <=> {x: 2})

class Hash
  def ==(other)
    puts :zero
    0
  end
end
p({x: 1} == {y: 2})
p({x: 1} <=> {y: 2})

class Hash
  def ==(other)
    puts :zero_or_nil
    other[:ok] ? 0 : nil
  end
end
p({x: 1} == {ok: true})
p({x: 1} <=> {ok: true})
p({x: 1} <=> {ok: false})

class Hash
  def ==(other)
    puts :zero_or_false
    other[:ok] ? 0 : false
  end
end
p({x: 1} == {ok: true})
p({x: 1} <=> {ok: true})
p({x: 1} <=> {ok: false})

class Hash
  def ==(other)
    puts :objects
    [Box.new]
  end
end
p(({x: 1} == {y: 2}).length)
p({x: 1} <=> {y: 2})

class Hash
  def ==(other)
    puts :nil_result
    nil
  end
end
p({x: 1} == {x: 1})
p({x: 1} <=> {x: 1})

class Hash
  def ==(other)
    puts :raise_result
    raise "boom"
  end
end
begin
  p({x: 1} <=> {y: 2})
rescue RuntimeError => e
  puts e.message
end
