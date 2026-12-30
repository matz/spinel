# A call on an untyped receiver whose target declares Hash[String, untyped],
# Hash[untyped, untyped] or Array[untyped] must convert typed Hash and Array
# arguments (positional, keyword, and class-method arms) instead of dropping
# the arm or failing the C build; an argument whose type a declared parameter
# cannot hold raises TypeError rather than NoMethodError.
# spinel: rbs-seed-run
class PrrhShop
  def create(body) = "made #{body.length} #{body["id"]} #{body["n"]}."
  def open(body) = "open #{body.length} #{body["id"]}"
  def merge_into(body) = ({ "a" => 1 }.merge(body)).length
  def create_any(body) = "any #{body.length}"
  def create_arr(items) = "arr #{items.length} #{items[0]}"
  def create_kw(body:) = "kw #{body.length} #{body["id"]} #{body["n"]}."
  def create_kw_arr(items:) = "kwarr #{items.length} #{items[0]}"
  def take_num(n:) = n + 1
  def self.s_create(body) = "screate #{body.length} #{body["id"]}"
  def self.s_create_kw(body:) = "skw #{body.length} #{body["id"]}"
end

class PrrhOther
  def create(body) = "other #{body.length} #{body["id"]}"
  def create_arr(items) = "oarr #{items.length} #{items[0]}"
  def self.s_create(body) = "sother #{body.length} #{body["id"]}"
end

class PrrhProd
  def self.make_ss = { "id" => "r" }
  def self.make_si = { "id" => 7 }
  def self.make_sp = { "id" => "r", "n" => 2 }
  def self.make_ia = [10, 20]
end

def prrh_catch
  yield
rescue TypeError
  "TypeError"
rescue NoMethodError
  "NoMethodError"
end

things = [PrrhShop.new, PrrhOther.new, 1]
classes = [PrrhShop, PrrhOther, 1]

# Hash[String, untyped] with typed, mixed, empty, and non-widenable hashes
puts things[0].create({ "id" => "r" })
puts things[0].create({ "id" => 1 })
puts things[0].create({ "id" => "r", "n" => 1 })
puts things[0].create({})
puts things[0].create(PrrhProd.make_ss)
puts things[0].create(PrrhProd.make_si)
puts things[0].create(PrrhProd.make_sp)
puts things[1].create({ "id" => "r" })

# Method named `open` must hit PrrhShop#open, not Kernel#open
puts things[0].open({ "id" => "r" })
puts things[0].open({ "id" => "r", "n" => 1 })

# Hash[untyped, untyped]
puts things[0].create_any({ "id" => "r" })
puts things[0].create_any({ "id" => "r", "n" => 1 })
puts things[0].create_any({ a: 1 })
puts things[0].create_any(PrrhProd.make_ss)

# Array[untyped] positional (literal and non-widenable) alongside Array[Integer]
puts things[0].create_arr([1, 2])
puts things[0].create_arr(["a", "b"])
puts things[0].create_arr(PrrhProd.make_ia)
puts things[1].create_arr([1, 2])

# Keyword arguments with Hash[String, untyped] and Array[untyped]
puts things[0].create_kw(body: { "id" => "r" })
puts things[0].create_kw(body: { "id" => "r", "n" => 1 })
puts things[0].create_kw(body: PrrhProd.make_ss)
puts things[0].create_kw_arr(items: [1, 2])
puts things[0].create_kw_arr(items: PrrhProd.make_ia)

# Boxed class-value arms with two classes
puts classes[0].s_create({ "id" => "r" })
puts classes[0].s_create(PrrhProd.make_ss)
puts classes[1].s_create(PrrhProd.make_ss)
puts classes[0].s_create_kw(body: PrrhProd.make_ss)
puts prrh_catch { classes[0].s_create(123) }
puts prrh_catch { classes[0].s_create_kw(body: 123) }

# Declared parameter that cannot hold the argument raises TypeError, not NoMethodError
puts prrh_catch { things[0].merge_into(123) }
puts prrh_catch { things[2].merge_into(123) }
puts prrh_catch { things[0].take_num(n: "oops") }
puts prrh_catch { things[0].take_num(n: 41) }
