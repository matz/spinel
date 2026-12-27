# a program's own Hash.new is given the block, where the program reads default_proc too
class Hash
  def self.new = block_given? ? :with_block : :without_block
end
p Hash.new { 1 }, Hash.new
p({}.default_proc)
