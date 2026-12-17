# The same method body runs through all these entry points.
def echo(value) = value
p echo(3)
fn = method(:echo).to_proc
p(fn === "text")
p fn.yield(2.5)
p fn[false]

def take(value) = value
p take(3)
p(method(:take) === nil)

def boxed(value) = value
p boxed(3)
p([method(:boxed)].first === "string")

def held(value) = value
p held(7)
p [method(:held)].first.call(nil)

def converted(value) = value
p [method(:converted).to_proc].first.yield("abc")

def maybe(n) = n > 0 ? nil : 3
def number(x) = x
p number(4)
p([method(:number)].first === maybe(1))
p [method(:number)].first.call(maybe(-1))
p [method(:number).to_proc].first.yield(maybe(1))

def keyword(value:) = value
p keyword(value: 4)
p [method(:keyword)].first.call(value: maybe(1))

def forward(fn, x) = fn.yield(x)
def read_back(x) = x
p read_back(7)
fn = method(:read_back).to_proc
p forward(fn, "x")
p forward(fn, nil)
p forward(fn, 3.8)
