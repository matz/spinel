# define_method in a loop over a list computed from constants
class Door
  STATES = { closed: { open: :opened, lock: :locked }, opened: { close: :closed }, locked: { unlock: :closed } }.freeze
  attr_reader :state
  def initialize = @state = :closed

  STATES.values.flat_map(&:keys).uniq.each do |ev|
    define_method(:"#{ev}!") do
      @state = STATES.dig(@state, ev) or raise ArgumentError, "no #{ev}"
      self
    end
    define_method(:"can_#{ev}?") { STATES[@state].key?(ev) }
  end
end
d = Door.new
p d.open!.close!.lock!.state, d.can_unlock?, d.can_open?
begin
  d.open!
rescue ArgumentError => e
  p e.message
end

class Client
  READ = %w[get head].freeze
  WRITE = %w[post put].freeze
  (READ + WRITE).each { |verb| define_method(verb) { |path| "#{verb.upcase} #{path}" } }
  (READ + WRITE).each_with_index { |verb, i| define_method("#{verb}_index") { i } }
end
c = Client.new
p c.get("/a"), c.put("/b"), c.post_index, Client.instance_methods(false).size

ROLES = { admin: 1, user: 2 }
class Account
  ROLES.keys.map(&:to_s).each { |r| define_method("#{r}?") { r } }
  ROLES.reject { |_, level| level > 1 }.keys.each { |r| define_method("only_#{r}") { ROLES[r] } }
end
a = Account.new
p a.admin?, a.user?, a.only_admin, a.respond_to?(:only_user)

module Fields
  TYPES = { name: { type: :string }, age: { type: :integer } }
  TYPES.select { |_, o| o[:type] == :integer }.keys.each { |f| define_method(:"#{f}_type") { TYPES[f][:type] } }
  TYPES[:name].keys.each { |k| define_method(:"name_#{k}") { k } }
end
class Person
  include Fields
end
p Person.new.age_type, Person.new.name_type, Person.new.respond_to?(:name_integer)

# The list is made once, before the body changes what it was made from
class ChangedInside
  TABLE = { a: { x: { y: 1 } } }.freeze
  TABLE[:a].values.flat_map(&:keys).each do |n|
    define_method(n) { "made #{n}" }
    TABLE[:a][:x] = nil
  end
  p TABLE
end
p ChangedInside.new.y

# A String the list makes, only looked at
class Names
  LIST = %i[x y].freeze
  LIST.map(&:to_s).each do |n|
    define_method("#{n}?") { [n.to_sym, "<#{n}>", n == "x"] }
  end
end
p Names.new.x?, Names.new.y?
