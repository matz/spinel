# A to_enum/enum_for method whose body has a write-only guard before its
# tail (an if/unless modifier that only assigns) answers the Enumerator to a
# blockless call: the write is no value the method hands out.
$g = 0

class WUnless
  def initialize; @a = [1, 2, 3]; @n = 1; end
  def each
    return enum_for(:each) unless block_given?
    @n = 5 unless @n > 3
    @a.each { |x| yield x + @n }
    self
  end
end

class WIf
  def initialize; @a = [1, 2, 3]; @n = 1; end
  def each
    return to_enum(:each) unless block_given?
    @n = 7 if @n < 3
    @a.each { |x| yield x * @n }
    self
  end
end

class WLocal
  def initialize; @a = [4, 5]; end
  def each
    return to_enum(:each) unless block_given?
    k = 0
    k = 2 if @a.size > 1
    @a.each { |x| yield x + k }
    self
  end
end

class WGlobal
  def initialize; @a = [1, 2]; end
  def each
    return enum_for(:each) unless block_given?
    $g = 9 unless @a.empty?
    @a.each { |x| yield x + $g }
    self
  end
end

class WNested
  def initialize; @a = [1, 2, 3]; end
  def each
    return to_enum(:each) unless block_given?
    begin
      @r = 1 if @a.empty?
      @a.each { |x| yield x }
    rescue => e
      @err = e.message if e
    else
      @ok = true if @a
    end
    self
  end
end

class WNamed
  def initialize; @a = [1, 2, 3]; @n = 0; end
  def items
    return enum_for(:items) unless block_given?
    @n = 1 unless @a.empty?
    @a.each { |x| yield x }
    nil
  end
end

a = WUnless.new
p a.each.to_a
r = a.each { |x| x }
p r.class
b = WIf.new
p b.each.to_a
r = b.each { |x| x }
p r.class
c = WLocal.new
p c.each.to_a
r = c.each { |x| x }
p r.class
d = WGlobal.new
p d.each.to_a
r = d.each { |x| x }
p r.class
e = WNested.new
p e.each.to_a
r = e.each { |x| x }
p r.class
w = WNamed.new
p w.items.to_a
p w.items { |x| x }
