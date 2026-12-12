module Hooks
  def append_features(base)
    self.instance_variable_set(:@seen, 7)
    super
  end
end

module M
  self.extend Hooks
end

class C
  include M
end

p M.instance_variable_get(:@seen)

module Finders
  def find_by(key) = [name, key]
end

module Repo
  self.extend Finders
  def self.label = :repo
end

class Plain
  self.extend Finders
end

p Repo.find_by(:id)
p Plain.find_by(:name)
p Repo.label
p Repo.is_a?(Finders)
