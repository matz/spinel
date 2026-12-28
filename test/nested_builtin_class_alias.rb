# new of a class inside a builtin one, called through a constant that holds it
def t(name)
  puts "#{name}: #{yield.inspect}"
rescue NoMethodError, NameError, ArgumentError, TypeError => e
  puts "#{name}: #{e.class}: #{e.message}"
end
Stat = 0
Pd = Enumerator::Product
Ch = Enumerator::Chain
St = File::Stat
module Hold; Pi = ::Enumerator::Product; def self.go = Pi.new([1], [2]).to_a; end
P2 = Pd
t("product") { Pd.new([1, 2], [3]).to_a }
t("splat") { a = [[1], [2, 3]]; Pd.new(*a).to_a }
t("none") { Pd.new.to_a }
t("size") { Pd.new([1, 2], [3, 4]).size }
t("class") { x = Pd.new([1]); [x.class, x.is_a?(Pd), Pd === x, x.instance_of?(Pd), x.is_a?(Ch)] }
t("case") { case Ch.new([1]) when Pd then 1 when Ch then 2 end }
t("chain") { Ch.new([1], [2]).to_a }
t("chain plus") { (Ch.new([1]) + [5]).to_a }
t("stat") { [St.new("/").directory?, St.new("/").class] }
t("holder") { [Hold.go, Hold::Pi.new([4]).to_a] }
t("alias of alias") { P2.new([7]).to_a }
t("name") { [Pd.name, Pd.to_s, St.name] }
t("in a method") { def mk(a) = Pd.new(a, a).to_a; mk([1, 2]) }
t("inspect") { Pd.new([1]).inspect }
t("stat missing") { begin; St.new("/no/such"); rescue Errno::ENOENT => e; e.class; end }
t("top level") { [Stat, St.new("/").directory?] }
