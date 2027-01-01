class Array
  def first_size = 1
  def second_size = 2
  private :first_size, :second_size
  alias length first_size unless ARGV.empty?
  alias length second_size unless ARGV.empty?
end
p [].length
p [].respond_to?(:length)
