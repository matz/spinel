# --emit-rbs leaves out main's ivars, set at the top level or in a top-level
# def: they are no class's, and RBS cannot declare ivars of main alone.
@count = 1
def label
  @name = "n"
end
label
p @count, @name
