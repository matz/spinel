# spinel: rbs-seed-run
# Sends by a computed name the subclass seed pass reads conservatively:
# arguments after an empty splat, a name inside the splat, and a computed
# name that is instance_variable_set. Each slot the subclass value can reach
# boxes, so the value keeps its class.
class UssPage < Array
end

class UssBox
  def one(x)
    @o = x
  end

  def o = @o
  def v = @v
end

b = UssBox.new
n = ARGV.empty? ? :one : :x
xs = []
b.send(n, *xs, *xs, UssPage.new([1]))
puts b.o.class
args = [:one, UssPage.new([2])]
b.send(*args)
puts b.o.class
m = ARGV.empty? ? :instance_variable_set : :x
b.send(m, :@v, UssPage.new([3]))
puts b.v.class
