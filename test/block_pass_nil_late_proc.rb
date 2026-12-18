# A block-pass local that is nil at one call and, at another, a proc a
# chain of calls returns: the block stays for the proc's call
class Box
  def mk3 = proc { |v| v * 10 }
  def mk2 = mk3
  def make = mk2
end

def run(x) = [1, 2].map(&x)

p run(nil).class
p run(Box.new.make)
