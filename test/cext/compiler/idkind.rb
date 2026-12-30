require_relative "idkind"

[:Foo, :FOO_1, :foo, :_foo, :foo1, :été, :Été, :@foo, :@@foo, :$foo,
 :$1, :$;, :$-w, :foo=, :Foo=, :[]=, :[], :foo?, :foo!, :==, :+, :<=>, :!,
 :"foo bar", :"@1", :"foo\0bar", :"", :"$12", :"$0", :"$123a", :"foo?=", :"@foo=", :"@@a=", :"$1=", :"$-é",
 :"!foo=", :"!Foo?=", :"!foo", :"!@foo="].each do |name|
  p IdKind.of(name)
end
