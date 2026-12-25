# After an undef of a builtin method, a call with a block argument still
# runs the block expression and its to_proc before NoMethodError.
class BlockSource
  def to_proc
    puts "to_proc ran"
    proc { |x| x }
  end
end

def make_block
  puts "make_block ran"
  BlockSource.new
end

class Array
  undef_method :each
  undef_method :map
end

begin
  [1].each(&make_block)
rescue NoMethodError => e
  puts e.message
end

begin
  [1].map(&make_block)
rescue NoMethodError => e
  puts e.message
end

begin
  [1].each(&nil)
rescue NoMethodError => e
  puts e.message
end

begin
  [1].each { |x| p x }
rescue NoMethodError => e
  puts e.message
end

# The program's own itself does not run in the error path.
class Array
  def itself
    puts "own itself"
    self
  end
end
begin
  [2].each(&make_block)
rescue NoMethodError => e
  puts e.message
end
