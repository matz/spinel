# A method with an enum_for guard that calls itself on another object of its
# class with its block: the inference of its value asked itself without end
# and the compiler overran its stack, and then it was refused as a method
# that splices itself. It is a function taking its block as a proc, as a
# method that calls itself on self is.
class Paged
  def initialize(page)
    @page = page
  end

  def each(&block)
    return enum_for(:each) unless block_given?
    block.call(@page)
    return if @page >= 2
    Paged.new(@page + 1).each(&block)
  end
end

Paged.new(1).each { |x| puts x }
