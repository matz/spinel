# A kernel with no entry (make test-host): the build passes no --ext-entry,
# and a script calls the methods of the table of --ext-class only. CRuby
# requires kernel/fluxpinel_cruby.rb and this file for the answer of
# test/host_bare.

require_relative "../../kernel/fluxpinel"

# The top level of the kernel calls Fluxpinel before the script runs. The
# script is the main program all the same (test/host_bare/toplevel.rb).
Fluxpinel.eval("$bare_early = [1, 2].sum")
Fluxpinel.session

module Bare
  class Tally
    attr_reader :n

    def initialize(n) = @n = n

    def add(k) = @n += k
  end

  def self.fib(n) = n < 2 ? n : fib(n - 1) + fib(n - 2)

  def self.tally(n) = Tally.new(n)

  # map is called on a receiver known at run time, so spinel compiles one for
  # the class
  class Shelf
    extend Enumerable

    def self.each
      yield 1
      yield 2
    end
  end

  def self.shelved(i) = [Shelf, [5]][i].map { |x| x + 1 }
end
