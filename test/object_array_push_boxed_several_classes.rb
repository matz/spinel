# A boxed value that can be one of several classes, pushed beside an
# object of another class, keeps the Array general (here the block value
# comes back through a recursive call made inside tap).
class Skip
  def name = "skip"
end
class Ok
  def name = "ok"
end
class Ng
  def name = "ng"
end
class Box
  attr_reader :items
  def initialize
    @items = []
  end
  def add(go)
    if go
      result = yield
      items << result if result
    else
      items << Skip.new
    end
  end
  def name = "box(#{items.map(&:name).join(",")})"
end
def check(v)
  if v.is_a?(Array)
    Box.new.tap do |b|
      v.each { |e| b.add(true) { check(e) } }
    end
  elsif v == 1
    Ok.new
  else
    Ng.new
  end
end
p check([1, 2]).name
Box.new.add(false) { nil }

class Box2
  def initialize; @items = []; end
  def add(go)
    if go
      @items << yield
    else
      @items << Skip.new
    end
  end
  def name = "box2(#{@items.map(&:name).join(",")})"
end
def check2(v)
  if v.is_a?(Array)
    Box2.new.then { |b| v.each { |e| b.add(true) { check2(e) } }; b }
  else
    v == 1 ? Ok.new : Ng.new
  end
end
p check2([1, [2], 1]).name
Box2.new.add(false) { nil }
