# A private top-level def called, bare or on `self.`, from a method of a
# class before the def has run: NameError or NoMethodError naming the
# instance (or class), and the def once it has run
class F
  def g = later
  def h = self.later
  def self.k = later
end
begin; F.new.g; rescue NameError => e; puts e.class, e.message; end
begin; F.new.h; rescue NameError => e; puts e.class, e.message; end
begin; F.k; rescue NameError => e; puts e.class, e.message; end
def later = :later
p F.new.g, F.new.h, F.k
