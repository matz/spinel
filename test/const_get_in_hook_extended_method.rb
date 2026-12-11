# const_get by a name the run gives, in a method of a module an included
# hook extends the class with, whose body the load record cannot follow
# (it prints): the class's ancestry as a whole is then not known, but the
# include it holds ran before any call of the method, so the included
# module's constant is found, as CRuby finds it.
# (the load path written: a file the compiler did not read may run, which stops
# the record's other reflections but not the ordering of the mixins it holds)
$LOAD_PATH << "lib"
module Validations
  class PresenceValidator; def self.kind = :presence; end
  class LengthValidator; def self.kind = :length; end
  module ClassMethods
    def validates(*attrs, **opts)
      opts.each_key do |k|
        key = "#{k.to_s.capitalize}Validator"
        validator = begin
          const_get(key)
        rescue NameError
          raise ArgumentError, "Unknown validator: '#{key}'"
        end
        puts "#{attrs.join(",")}: #{validator.kind}"
      end
    end
    def find(k) = p(const_get("#{k.to_s.capitalize}Validator"))
  end
  def self.included(base) = base.extend(ClassMethods)
end
class Person
  include Validations
  validates :name, presence: true
  validates :age, :name, length: true
end
Person.find(:presence)
begin
  Person.validates(:x, nope: true)
rescue ArgumentError => e
  puts e.message
end
