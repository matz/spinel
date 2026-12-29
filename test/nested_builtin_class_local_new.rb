# .new on a local that holds a builtin class inside another one: Enumerator::Chain, Enumerator::Product, File::Stat
def t(name)
  puts "#{name}: #{yield.inspect}"
rescue StandardError, NotImplementedError => e
  puts "#{name}: #{e.class}: #{e.message}"
end
t("chain") { k = Enumerator::Chain; k.new([1, 2], [3]).to_a }
t("chain splat") { k = Enumerator::Chain; a = [[1], [2]]; k.new(*a).to_a }
t("chain none") { k = Enumerator::Chain; k.new.to_a }
t("product") { k = Enumerator::Product; k.new([1, 2], [3]).to_a }
t("product size") { k = Enumerator::Product; k.new([1, 2], [3, 4]).size }
t("product splat") { k = Enumerator::Product; a = [[1], [2]]; k.new(*a).to_a }
t("stat") { k = File::Stat; k.new("/").directory? }
t("stat missing") { k = File::Stat; k.new("/nosuch").class rescue $!.class }
t("copy") { k = Enumerator::Chain; j = k; j.new([1], [2]).to_a }
t("name") { k = Enumerator::Chain; [k.name, k == Enumerator::Chain, k.instance_of?(Class)] }
t("is_a") { k = Enumerator::Chain; k.new([1]).is_a?(k) }
t("same class twice") { k = Enumerator::Chain; k = Enumerator::Chain; k.new([1], [2]).to_a }
t("outer read") { k = Enumerator::Chain; [1, 2].map { |x| k.new([x], [0]).to_a } }
t("lambda") { k = Enumerator::Product; -> { k.new([1], [2]).to_a }.call }
t("two classes") { k = Enumerator::Chain; k = Array if ARGV.empty?; k.new(1, 0) }
def m
  k = Enumerator::Product
  k.new([1, 2]).each { |x| p x }
  nil
end
t("method") { m }
module Own
  module Enumerator
    class Chain
      def initialize(*a) = @a = a
      def to_a = [:own, @a]
    end
  end
  def self.go = (k = Enumerator::Chain; k.new(1).to_a)
end
t("own") { Own.go }
