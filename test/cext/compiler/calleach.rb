require_relative "calleach"

class Items
  def each
    block_given? ? :with_block : :without_block
  end
end

class Broken
  def each = raise "stop"
end

p CallEach.iterate(Items.new)
p CallEach.iterate(Items.new) { raise "unexpected block" }
p CallEach.iterate([1, 2, 3]) { raise "unexpected block" }.to_a
begin
  CallEach.iterate(Broken.new)
rescue RuntimeError => e
  p e.message
end
