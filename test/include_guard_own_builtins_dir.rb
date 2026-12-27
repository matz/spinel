# a program's file in a directory named builtins/ is the program's: its own include? decides the guard
require_relative "fixtures/builtins/picky"
p Picky.include?(Extra), Picky.ancestors.include?(Extra), Picky.new.respond_to?(:extra)
