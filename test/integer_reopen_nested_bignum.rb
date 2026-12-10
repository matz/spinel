# spinel: int64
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
# (Its def may run at any time, so a call of eager on a Bignum is refused.)
def load_eager = require_relative("fixtures/integer_reopen_nested_bignum/eager")
load_eager
class Integer
  def eager = :outer
end
module EagerLoad
  require_relative "fixtures/integer_reopen_nested_bignum/eager"
end
p 5.eager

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
# (Either may run, so a call of dmark or cmark on a Bignum is refused.)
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
p 5.dmark, 5.cmark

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

# A method a `class ::Integer` in a module body leaves private takes no
# call with a receiver.
module PrivScope
  class ::Integer
    private
    def pstamp = :secret
  end
end
p((5.pstamp rescue $!.class), ((2**70).pstamp rescue $!.class))

# A call ahead of a later definition of the name runs the definition before
# it, and a call after runs the later one.
class Integer
  def vstamp = :outer
end
p 5.vstamp, (2**70).vstamp
module VerScope
  class ::Integer
    def vstamp = :inner
  end
end
p 5.vstamp, (2**70).vstamp

# A `#<SPINEL_SOURCE>` marker in a required file leaves its reopen there.
module Marked
  require_relative "fixtures/integer_reopen_nested_bignum/marked"
end
p 5.marked, (2**70).marked

# A def under an `if` that runs replaces the method for a Fixnum (a call on
# a Bignum is refused: test/reject/integer_reopen_branch_bignum.rb).
module BranchScope
  class ::Integer
    def bstamp = :first
  end
end
unless ENV["SPINEL_TEST_NO_SUCH_VARIABLE"]
  class Integer
    def bstamp = :branch
  end
end
p 5.bstamp

# A def, a block or a lambda whose calls run after each def of the name
# takes the latest one: two reopens, two defs in one reopen, and a later
# reopen ahead of the def's only call.
class Integer
  def rstamp = :v1
end
class Integer
  def rstamp = :v2
end
def rlook = (2**70).rstamp
p rlook, (2**70).rstamp, [1].map { (2**70).rstamp }
class Integer
  def dstamp = :v1
  def dstamp = :v2
end
def dlook = (2**70).dstamp
p dlook
class Integer
  def lstamp = :v1
end
def llook = (2**70).lstamp
class Integer
  def lstamp = :v2
end
p llook

# A later def the copy cannot take (it reads its module's bare constant)
# leaves the earlier def to a call ahead of it. (A call after it on a
# Bignum is refused: test/reject/integer_reopen_opaque_bignum.rb.)
class Integer
  def ostamp = :top
end
p((2**70).ostamp)
module OpaqueScope
  OTOKEN = :scoped
  class ::Integer
    def ostamp = OTOKEN
  end
end
p 5.ostamp

# A def under an `if` ahead of the last def of the name leaves the last
# one to a call after both.
if ENV["SPINEL_TEST_NO_SUCH_VARIABLE"].nil?
  module CondEarly
    class ::Integer
      def fstamp = :branch
    end
  end
end
class Integer
  def fstamp = :final
end
p 5.fstamp, (2**70).fstamp

# A file two module bodies require loads at the first: a call ahead of
# both runs the def before them, and a call after them runs the file's.
class Integer
  def tstamp = :first
end
p((2**70).tstamp)
module ReqA
  require_relative "fixtures/integer_reopen_nested_bignum/twice_req"
end
module ReqB
  require_relative "fixtures/integer_reopen_nested_bignum/twice_req"
end
p((2**70).tstamp)

# Each def of a name has its own visibility: a call ahead of a later
# private def runs the earlier, public one, and a call after it raises.
class Integer
  def wstamp = :pub
end
p((2**70).wstamp)
module WScope
  class ::Integer
    private
    def wstamp = :priv
  end
end
p(((2**70).wstamp rescue $!.class), (5.wstamp rescue $!.class))

# A `private :m` in a reopen with no def of m makes the def before it
# private until a later def; a bare `private` above a def makes that def
# private. A call ahead of the later def raises NoMethodError.
class Integer
  def pbstamp = :a
end
class Integer
  private :pbstamp
end
p(((2**70).pbstamp rescue $!.class))
module PBScope
  class ::Integer
    def pbstamp = :c
  end
end
p((2**70).pbstamp)

class Integer
  def pnstamp = :a
end
p((2**70).pnstamp)
class Integer
  private
  def pnstamp = :b
end
p(((2**70).pnstamp rescue $!.class))
module PNScope
  class ::Integer
    def pnstamp = :c
  end
end
p((2**70).pnstamp)

