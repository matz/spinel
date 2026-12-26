# A visibility word in a class body whose argument names the method only
# through an expression (an index, a concatenation, a local written in a
# branch, a call): the word changes that method, as when the name is
# written as a literal.
class Shelf
  def self.pick(n) = n
  def first = 1
  def second = 2
  def third = 3
  def d = 7
  private [:first, 1][0]
  private "sec" + "ond"
  n = ARGV.size > 9 ? :first : :third
  protected n
  private pick(:d)
  public pick(:d)
  class << self
    def cm = 8
    private [:cm][0]
  end
end

module Hidden
  def x = 9
  private %i[x y][0]
end

s = Shelf.new
%i[first second third d].each do |m|
  puts "#{m}: #{s.public_send(m)}"
rescue NoMethodError
  puts "#{m}: NoMethodError"
end
begin
  p Shelf.cm
rescue NoMethodError
  puts "cm: NoMethodError"
end
p Shelf.private_instance_methods(false).sort
p Shelf.protected_instance_methods(false)
p Hidden.private_instance_methods.sort
