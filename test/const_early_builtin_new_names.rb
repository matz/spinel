# Reopening a builtin to add a name no builtin has changes no operator: the
# constants after `1 << BITS` need no "assigned yet?" test at a read.
module Kernel
  private

  def cebn_kernel(x) = x + 1
end

class Integer
  def cebn_double = self * 2
end

module CebnBox
  BITS = 8
  SIZE = 1 << BITS

  def self.fill(sums, cells)
    cells.each { |c| sums[(c * STRIDE) % SIZE] += c }
  end

  STRIDE = 7
end

sums = Array.new(CebnBox::SIZE, 0)
4.times { CebnBox.fill(sums, [1, 2, 300]) }
p sums.sum, cebn_kernel(4), 3.cebn_double, CebnBox::STRIDE
