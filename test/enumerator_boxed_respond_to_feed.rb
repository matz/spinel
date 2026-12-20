# An Enumerator answers respond_to?(:feed) and respond_to?(:with_object)
# also when held as a boxed value or asked with a name the run computes.
e = [1, 2].each
x = [e, 1].first
p x.respond_to?(:feed), e.respond_to?(:feed)
p x.respond_to?(:with_object), x.respond_to?(:peek_values)
p [:feed, :with_object, :next].map { |m| e.respond_to?(m) }
p [:feed, :with_object].map { |m| x.respond_to?(m) }
p x.next
x.feed(:a)
p x.next
