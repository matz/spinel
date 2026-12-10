# A braceless keyword hash whose parameter the rest of the program made a Hash with keys of any class,
# on a receiver only known at run time: the method's arm was dropped from the dispatch, and the call
# answered NoMethodError. (json and net/https bring in the other #update methods.)
require "json"
require "net/https"

class Lit
  attr_reader :sql
  def initialize(sql) = @sql = sql
end

class Table
  def where(conditions) = [self, 1, nil][conditions.size - 1]
  def update(values)
    values.each { |name, value| puts "#{name.inspect} #{value.is_a?(Lit) ? value.sql : value.inspect}" }
    values.size
  end
end

class Record
  def self.dataset = raise(NotImplementedError, "dataset")
  def self.where(conditions) = dataset.where(conditions)
  def self.checked(values) = values
  def initialize(row) = @row = row
  def id = @row["id"]

  def update(values)
    changed = changes(values)
    self.class.dataset.where(id: id).update(changed)
  end

  def changes(values)
    changed = {}
    self.class.checked(values).each do |name, value|
      changed[name] = value unless value == @row[name.to_s]
    end
    changed
  end
end

class Product < Record
  def self.dataset = Table.new
end

class Archive
  def where(conditions) = self
  def update(text) = "archive #{text}"
end

class OldProduct < Record
  def self.dataset = Archive.new
end

module Checkout
  def self.validate(params)
    contact = params["contact"].is_a?(Hash) ? params["contact"] : {}
    items = params["items"].map { |i| { slug: i["slug"], qty: i["qty"] } }
    [{ name: contact["name"], items: items }, []]
  end

  def self.call(params)
    normalized, errors = validate(params)
    reserve(normalized)
  end

  def self.reserve(normalized) = normalized[:items].map { |line| take_stock(line[:slug], line[:qty]) }
  def self.take_stock(slug, qty) = Product.where(slug: slug).update(stock: Lit.new("stock - #{qty}"))
end

p Checkout.call({ "contact" => { "name" => "A" }, "items" => [{ "slug" => "board", "qty" => 2 }] })
p OldProduct.where(id: 1).update("x")
