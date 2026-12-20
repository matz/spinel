class Catalog
  def fill
    @items = ["old", 0]
    source = [1]
    @items &&= source
    GC.start
    source << 2
    p @items
  end

  def self.fill
    @items = ["old", 0] unless ARGV.empty?
    source = [3]
    result = (@items ||= source)
    source << 4
    p result
    p @items
  end

  def via_array(a)
    @items = ["old", 0]
    source = a.to_a
    @items &&= source
    source << 5
    p a
    plain = [6]
    other = Array(plain)
    @items &&= other
    other << 7
    p plain
    a = [8]
    local = a.to_a
    @items &&= local
    local << 9
    p a
  end
end
Catalog.new.fill
Catalog.fill
Catalog.new.via_array([4])
