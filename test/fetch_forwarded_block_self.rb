# The block a method hands on to fetch with `&blk` is its caller's code: its self, its locals, its `yield`,
# `return` and `break` are those of the method it is written in.
class Shelf
  def initialize
    @books = { "a" => "Atlas" }
    @list = [1, 2]
    @mixed = [1, "two"]
    @sym = { a: 1 }
    @label = "shelf"
  end

  def book(key, &blk) = @books.fetch(key, &blk)
  def at(key, &blk) = @list.fetch(key, &blk)
  def mixed(key, &blk) = @mixed.fetch(key, &blk)
  def count(key, &blk) = @sym.fetch(key, &blk)
  def put(key, value) = @books[key] = value

  def env(key, &blk)
    ENV.fetch(key, &blk)
  end

  def through(key, &blk) = book(key, &blk)
end

class Desk
  def initialize
    @near = Shelf.new
    @far = Shelf.new
    @label = "desk"
    @asked = 0
  end

  def label = @label

  def own(key)
    @near.book(key) { "#{@label} #{label}" }
  end

  def nested(key)
    @near.book(key) do
      @far.book(key) do
        @asked += 1
        @far.put(key, "#{@label} #{@asked}")
      end
    end
  end

  def deep(key)
    @near.through(key) { |k| @far.through(k) { |j| "#{k}#{j} #{@label}" } }
  end

  def same_name(key)
    value = "outer"
    @near.book(key) { |key| "#{key} #{value} #{@label}" }
  end

  def index(key) = @near.at(key) { |i| i * 10 + @asked }
  def mixed(key) = @near.mixed(key) { |i| "#{i} #{@label}" }
  def count(key) = @near.count(key) { |k| "#{k} #{@label}" }
  def env = @near.env("NO_SUCH_NAME_HERE") { |k| "#{k} #{@label}" }

  def yields(key)
    @near.book(key) { |k| yield k, @label }
  end

  def block_call(key, &blk)
    @near.book(key) { |k| blk.call(k, @label) }
  end

  def returns(key)
    @near.book(key) { return "returned #{@label}" }
    "found"
  end

  def breaks(key)
    got = @near.book(key) { break "broke #{@label}" }
    "got #{got}"
  end

  def nexts(key)
    @near.book(key) do |k|
      next "next #{@label}" if k == "n"
      "last #{@label}"
    end
  end
end

desk = Desk.new
p desk.own("a"), desk.own("b")
p desk.nested("c"), desk.nested("c"), desk.nested("a")
p desk.deep("d")
p desk.same_name("e")
p desk.index(1), desk.index(7)
p desk.mixed(1), desk.mixed(7)
p desk.count(:a), desk.count(:b)
p desk.env
p desk.yields("f") { |k, l| "#{k}/#{l}" }
p desk.block_call("g") { |k, l| "#{k}-#{l}" }
p desk.returns("a"), desk.returns("h")
p desk.breaks("a"), desk.breaks("h")
p desk.nexts("n"), desk.nexts("m")
