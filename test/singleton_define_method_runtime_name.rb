# singleton_class.define_method by a name the run gives, in a class method
# on its own class or in a module method an extend copies into one (a large
# application's class attributes): the class answers the Symbol it defined,
# and the rest of the class body runs on. No code of the program calls a
# method so defined: the run's edit log keeps it.
module Labels
  def label_default(*names)
    names.each do |name|
      singleton_class.define_method("#{name}_default") { name.to_s }
    end
  end
  def label_owner(*names)
    names.each do |name|
      owner_method = :"__label_#{name}_owner"
      define_label(owner_method, self)
    end
  end
  def define_label(method_name, value)
    singleton_class.define_method(method_name) { value }
  end
end

class Conf
  extend Labels
  def self.make(name) = singleton_class.define_method(name) { 1 }
  label_default :color, :size
  label_owner :kind
  LIMIT = 3
end
module Store
  extend Labels
  label_default :shelf
  const_set("K", Class.new(Conf))
end
p Conf.make(:made_here), Conf::LIMIT, Store::K.superclass
