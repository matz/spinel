require_relative "defclass"
p DefClass::Parent.new.answer
p DefClass::Child.new.answer, DefClass::Child.new.other
p DefClass::Child.superclass
p DefClass.build.own, DefClass.build.answer
p defined?(IgnoredName)
