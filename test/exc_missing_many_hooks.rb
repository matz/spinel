# more than 32 exception classes with a method_missing: an exception of another
# class raises for the name as written
class E1 < StandardError
  def method_missing(name, *args) = [1, name, *args]
end
class E2 < StandardError
  def method_missing(name, *args) = [2, name, *args]
end
class E3 < StandardError
  def method_missing(name, *args) = [3, name, *args]
end
class E4 < StandardError
  def method_missing(name, *args) = [4, name, *args]
end
class E5 < StandardError
  def method_missing(name, *args) = [5, name, *args]
end
class E6 < StandardError
  def method_missing(name, *args) = [6, name, *args]
end
class E7 < StandardError
  def method_missing(name, *args) = [7, name, *args]
end
class E8 < StandardError
  def method_missing(name, *args) = [8, name, *args]
end
class E9 < StandardError
  def method_missing(name, *args) = [9, name, *args]
end
class E10 < StandardError
  def method_missing(name, *args) = [10, name, *args]
end
class E11 < StandardError
  def method_missing(name, *args) = [11, name, *args]
end
class E12 < StandardError
  def method_missing(name, *args) = [12, name, *args]
end
class E13 < StandardError
  def method_missing(name, *args) = [13, name, *args]
end
class E14 < StandardError
  def method_missing(name, *args) = [14, name, *args]
end
class E15 < StandardError
  def method_missing(name, *args) = [15, name, *args]
end
class E16 < StandardError
  def method_missing(name, *args) = [16, name, *args]
end
class E17 < StandardError
  def method_missing(name, *args) = [17, name, *args]
end
class E18 < StandardError
  def method_missing(name, *args) = [18, name, *args]
end
class E19 < StandardError
  def method_missing(name, *args) = [19, name, *args]
end
class E20 < StandardError
  def method_missing(name, *args) = [20, name, *args]
end
class E21 < StandardError
  def method_missing(name, *args) = [21, name, *args]
end
class E22 < StandardError
  def method_missing(name, *args) = [22, name, *args]
end
class E23 < StandardError
  def method_missing(name, *args) = [23, name, *args]
end
class E24 < StandardError
  def method_missing(name, *args) = [24, name, *args]
end
class E25 < StandardError
  def method_missing(name, *args) = [25, name, *args]
end
class E26 < StandardError
  def method_missing(name, *args) = [26, name, *args]
end
class E27 < StandardError
  def method_missing(name, *args) = [27, name, *args]
end
class E28 < StandardError
  def method_missing(name, *args) = [28, name, *args]
end
class E29 < StandardError
  def method_missing(name, *args) = [29, name, *args]
end
class E30 < StandardError
  def method_missing(name, *args) = [30, name, *args]
end
class E31 < StandardError
  def method_missing(name, *args) = [31, name, *args]
end
class E32 < StandardError
  def method_missing(name, *args) = [32, name, *args]
end
class E33 < StandardError
  def method_missing(name, *args) = [33, name, *args]
end
class E34 < StandardError
  def method_missing(name, *args) = [34, name, *args]
end
class E35 < StandardError
  def method_missing(name, *args) = [35, name, *args]
end
class E36 < StandardError
  def method_missing(name, *args) = [36, name, *args]
end
class E37 < StandardError
  def method_missing(name, *args) = [37, name, *args]
end
class E38 < StandardError
  def method_missing(name, *args) = [38, name, *args]
end
class E39 < StandardError
  def method_missing(name, *args) = [39, name, *args]
end
class E40 < StandardError
  def method_missing(name, *args) = [40, name, *args]
end
class Plain < StandardError
end
[E1, E33, E40, Plain, RuntimeError].each do |k|
  raise k, "x"
rescue => e
  p((e.zork(1) rescue [$!.class, $!.name, $!.args]))
end
