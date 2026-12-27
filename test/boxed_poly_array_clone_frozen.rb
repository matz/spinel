# clone of a frozen boxed Array of mixed elements keeps it frozen.
fa = [[3, "a"], nil][0].freeze
p fa.clone.frozen?, fa.dup.frozen?, fa.clone(freeze: false).frozen?
fc = [[3, 1], nil][0]
fc.map! { |x| x }
fc.freeze
p fc.clone.frozen?
p((fc.clone << 1 rescue $!.class))
