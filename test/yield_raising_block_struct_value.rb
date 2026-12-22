# A yield whose block only raises answers the rescue's value, of a type that C holds as a struct.
def cls; yield; rescue NoMethodError => e; e.class; end
def range; yield; rescue NoMethodError; (1..2); end
def frange; yield; rescue NoMethodError; (1.0..2.0); end
def srange; yield; rescue NoMethodError; ("a".."b"); end
def cpx; yield; rescue NoMethodError; Complex(1, 2); end
def rat; yield; rescue NoMethodError; Rational(1, 2); end
def const; yield; rescue NoMethodError; String; end

p cls { nil.foo }
p cls { 1.foo }
p cls { 1.class }
p range { nil.foo }
p frange { nil.foo }
p srange { nil.foo }
p cpx { nil.foo }
p rat { nil.foo }
p const { nil.foo }
