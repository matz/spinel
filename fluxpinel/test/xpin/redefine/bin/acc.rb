require_relative "../lib/acc"
require "tsort"
def label = "acc"
puts Acc.new(2).twice
load ARGV.fetch(0)
puts Acc.new(3).twice, label
class Order
  include TSort
  def tsort_each_node(&b) = [1, 2].each(&b)
  def tsort_each_child(n, &b) = (n == 1 ? [2] : []).each(&b)
end
p Order.new.tsort
