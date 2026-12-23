# a bare super in a ruby2_keywords method passes the keywords
module Init
  def initialize(*)
    super
  end
  ruby2_keywords(:initialize)
end
class Config
  prepend Init
  def initialize(app:, env:) = p([app, env])
end
Config.new(app: 1, env: 2)
class Plain; def initialize(*a, **k) = p([a, k]); end
class Kid < Plain; ruby2_keywords def initialize(first, *rest); super; end; end
Kid.new(1, 2, k: 3); Kid.new(1, { k: 3 }); Kid.new(1)

# into the builtin initialize of an exception, which takes the keywords as its message
class Bare < StandardError; ruby2_keywords def initialize(*) = super; end
p Bare.new(k: 1).message, Bare.new("x").message, Bare.new.message
class Named < ArgumentError; ruby2_keywords def initialize(*a) = super; end
p Named.new(Hash.ruby2_keywords_hash({ k: 1 })).message, Named.new({ k: 1 }).message
class Spread < StandardError; ruby2_keywords def initialize(*a) = super(*a); end
p Spread.new(k: 1).message
class Rest < StandardError; def initialize(**kw) = super; end
p Rest.new(k: 1).message, Rest.new.message
class Key < StandardError; def initialize(k:) = super(k: k); end
p Key.new(k: 1).message
