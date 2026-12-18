# A name no method takes, called in a `class << self` body: CRuby raises
# NoMethodError there. Refused.
class K
  class << self
    nosuch_thing(1)
  end
end
