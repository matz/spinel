# A parameter that defaults to ENV, which a send of a run-time name binds only once the send's own receiver is typed,
# after the calls on the parameter were made ones on ENV: they are the parameter's again.
ENV["ZZ_PROXY"] = "one"
class Options
  def self.with(options, &block) = options.instance_eval(&block)
end
class Fields
  def initialize(expected) = @expected = expected
  def matches?(actual)
    @expected.all? do |name, value|
      got = actual.public_send(name)
      value.is_a?(Fields) ? value.matches?(got) : got == value
    end
  end
end
class Predicate
  def initialize(name, args)
    @name = name
    @args = args
  end
  def matches?(actual)
    actual.public_send(@name, *@args) ? true : false
  end
end
class Wishes
  def method_missing(name, *args) = Predicate.new(name, args)
  def respond_to_missing?(name, all = false) = true
end
class Site
  def proxies(env = ENV) = env.keys.select { |key| key.start_with?("ZZ_") }
  def values(env = ENV) = env.values.include?("one")
  def pairs(env = ENV) = [env.to_a.assoc("ZZ_PROXY"), env.assoc("ZZ_PROXY"), env.rassoc("one"), env.slice("ZZ_PROXY")]
  def names(env = ENV) = [env.key("one"), env.invert["one"], env.to_h["ZZ_PROXY"], env.to_hash["ZZ_PROXY"]]
  def tests(env = ENV) = [env.empty?, env.value?("one"), env.has_value?("two"), env.except("ZZ_PROXY").key?("ZZ_PROXY")]
end
# (a program's object answers with its own value? and to_hash, not the names ENV's snapshot takes for them)
class Box
  def value?(v) = "own #{v}"
  def has_value?(v) = "other"
  def to_hash = {"k" => "hash"}
  def to_h = {"k" => "h"}
end
class Site
  def told(env = ENV) = puts(env.value?("one"), env.to_hash["k"].inspect)
end
site = Site.new
p site.proxies, site.values, site.pairs, site.names, site.tests
p Wishes.new.proxies({"ZZ_A" => "1"}).class
site.told
Wishes.new.told(Box.new).matches?(site)
