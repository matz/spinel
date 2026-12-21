# A singleton class has its own id. Freezing the attached class also
# freezes its singleton class, but the reverse does not hold.
class First
end
class Second
end
First.singleton_class.freeze
p First.frozen?, First.singleton_class.frozen?
p Second.frozen?, Second.singleton_class.frozen?
Second.freeze
p Second.frozen?, Second.singleton_class.frozen?
