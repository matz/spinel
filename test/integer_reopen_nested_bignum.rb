# A reopen of Integer that is not a top-level statement of the program --
# the top level of a file required from inside a module body, which Ruby
# loads at the top level, and a `class ::Integer` in a module body --
# reaches a Bignum as a top-level reopen does. So does a `class ::Float`.
# A `class Integer` nested in a module without `::` is the module's own
# constant and keeps its own methods.
module Outer
  require_relative "fixtures/integer_reopen_nested_bignum/int_twice"
end

module Helpers
  class ::Integer
    def thrice = self * 3
  end

  class ::Float
    def halve = self / 2
  end

  class Integer
    def self.own = :own_integer
    def own_only = :mine
  end
end

p 5.twice, (2**70).twice
p 5.thrice, (2**70).thrice
p 3.0.halve
p Helpers::Integer.own, Helpers::Integer.new.own_only
p 5.respond_to?(:own_only), Helpers::Integer == ::Integer

# A later top-level definition of the same name replaces a nested or
# required-file one, and a later nested or required-file one replaces an
# earlier top-level one, in load order.
module A
  require_relative "fixtures/integer_reopen_nested_bignum/clash"
end
class Integer
  def clash = :top
  def late = :top_first
end
module H
  class ::Integer
    def clash2 = :nested
  end
end
class Integer
  def clash2 = :top_later
end
module B
  require_relative "fixtures/integer_reopen_nested_bignum/late"
end
p 5.clash, (2**70).clash, 5.clash2, (2**70).clash2, 5.late, (2**70).late

# A file required inside a method body loads when the method runs: its
# reopen is not there before.
def load_inmeth = require_relative("fixtures/integer_reopen_nested_bignum/inmeth")
p((5.inmeth rescue $!.class))
load_inmeth
p 5.inmeth

# A file required inside a method and in a module body loads where the
# method runs, first here, and the module body's require loads nothing.
def load_eager = require_relative("fixtures/integer_reopen_nested_bignum/eager")
load_eager
class Integer
  def eager = :outer
end
module EagerLoad
  require_relative "fixtures/integer_reopen_nested_bignum/eager"
end
p 5.eager, (2**70).eager

# A file required in two module bodies loads at the one that runs first:
# early.rb's, ahead of the def of mark, and Late's require loads nothing.
class Integer
  def mark2 = :zero
end
require_relative "fixtures/integer_reopen_nested_bignum/early"
class Integer
  def mark = :middle
end
module Late
  require_relative "fixtures/integer_reopen_nested_bignum/shared"
end
p 5.mark, (2**70).mark, 5.mark2, (2**70).mark2

# A receiverless call in a `class ::Integer` method calls Integer's method,
# defined in a nested or a top-level reopen, ahead of a top-level def.
def helper = :top
module HelperScope
  class ::Integer
    def helper = :integer
    def token = helper
  end
end
class Integer
  def token2 = helper
end
p 5.token, (2**70).token, 5.token2, (2**70).token2

# A bare constant in a `class ::Integer` method in a module body is looked
# up in the module first.
TOKEN = :top
module ConstScope
  TOKEN = :nested
  class ::Integer
    def ctoken = TOKEN
  end
end
p 5.ctoken

# A `class ::Integer` in a module body of a file required inside a method,
# and one under an `if` that does not run, leave the earlier definition.
class Integer
  def dmark = :eager
  def cmark = :plain
end
def load_deferred_body = require_relative("fixtures/integer_reopen_nested_bignum/deferred_body")
module CondReopen
  if ENV["SPINEL_TEST_NO_SUCH_VARIABLE"]
    class ::Integer
      def cmark = :cond
    end
  end
end
p 5.dmark, (2**70).dmark, 5.cmark, (2**70).cmark

# A reopen nested in a top-level reopen of Integer runs at its place in the
# body: a def after it replaces its method, and a def before it is replaced.
class Integer
  class ::Integer
    def stamp = :inner
  end
  def stamp = :outer
end
class Integer
  def stamp2 = :outer
  class ::Integer
    def stamp2 = :inner
  end
end
class Integer
  class ::Integer
    def stamp3 = :first
  end
  def stamp3 = :middle
  class ::Integer
    def stamp3 = :second
  end
end
class Integer
  class ::Integer
    class ::Integer
      def stamp4 = :deepest
    end
    def stamp4 = :inner
  end
end
class Integer
  def stamp5 = :before
  require_relative "fixtures/integer_reopen_nested_bignum/inbody"
end
class Integer
  module InBody
    class ::Integer
      def stamp6 = :in_module
    end
  end
  def stamp6 = :outer
end
p 5.stamp, (2**70).stamp, 5.stamp2, (2**70).stamp2, 5.stamp3, (2**70).stamp3
p 5.stamp4, (2**70).stamp4, 5.stamp5, (2**70).stamp5, 5.stamp6, (2**70).stamp6
