# A Method of a Data class's class method made in a lambda raises NameError
# when called before the def runs, and binds the def once it has run.
D = Data.define(:x)
l = -> { D.method(:z).call }
p((l.call rescue :ne))
def D.z = 3
p l.call
