require "json"

# json includes a module in Object: a super that finds no method still
# goes to method_missing, with its block
class Base
  def method_missing(name, *args, **opts, &blk) = [name, args, opts, blk&.call]
  def respond_to_missing?(name, priv = false) = true
end

class Table < Base
  def create_table(name, **opts)
    if block_given?
      super { yield + 1 }
    else
      super
    end
  end

  def self.method_missing(name, *args, &blk) = [:self, name, args, blk&.call]
  def self.build(x, &blk) = super
end

p Table.new.create_table(:a, id: 1) { 2 }
p Table.new.create_table(:a)
p Table.build(3) { 4 }

class Plain
  def missing_one(&blk) = super
  def to_json(*args) = "plain:" + super.class.name
end

begin
  Plain.new.missing_one { 1 }
rescue NoMethodError => e
  puts e.message[/\Asuper: no superclass method 'missing_one'/]
end
puts Plain.new.to_json
