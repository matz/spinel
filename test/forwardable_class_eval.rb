# frozen_string_literal: true
require "forwardable"

class Box
  extend Forwardable
  METHODS = %i[size empty?].freeze

  def initialize(items)
    @items = items
  end

  class_eval <<~RUBY
    def_delegators :@items, *METHODS
    def_delegator :@items, :first, :head
  RUBY
end

class Svc
  extend SingleForwardable

  @store = [10, 20, 30]
  class_eval "def_single_delegators :@store, :last, :length"
end

b = Box.new([1, 2, 3])
puts b.size
puts b.empty?
puts b.head
puts Svc.last
puts Svc.length
