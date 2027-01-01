require_relative "ownclass"
p Builder.made == Builder
p Factory.made == Factory
p Builder.new.respond_to?(:made)
p Builder.own == Builder.singleton_class
p Builder.retained == Builder.singleton_class
p Factory.own == Factory.singleton_class
