# A class body's macro given keywords where its last parameter is positional:
# they are one Hash, as a call passes them.
class Base
  def self.option(name, opts)
    define_method(name) { opts }
  end
  def self.maybe(name, opts = {})
    define_method(name) { opts.size }
  end
  def self.many(name, *rest)
    define_method(name) { rest }
  end
  def self.only(opts)
    opts.each { |k, v| define_method(k) { v } }
  end
  def self.limit(name, max: 10)
    define_method(name) { max }
  end
end
class Post < Base
  option :title, max: 80, null: false
  option :body, { max: 9 }
  maybe :none
  maybe :two, a: 1, b: 2
  many :list, 1, a: 2
  many :bare, a: 3
  only draft: true, rank: 7
  limit :low
  limit :high, max: 99
end
x = Post.new
p x.title, x.body, x.none, x.two, x.list, x.bare, x.draft, x.rank, x.low, x.high

# one object, the same at each call
p x.title.equal?(x.title)
x.title[:max] = 5
p Post.new.title

# a value read from a constant
MAX = 80
class Limits
  def self.limit(name, opts)
    define_method(name) { opts }
  end
  def self.bound(name, **opts)
    define_method(name) { opts }
  end
  limit :title, max: MAX, min: 1
  bound :body, max: MAX
end
p Limits.new.title, Limits.new.body
