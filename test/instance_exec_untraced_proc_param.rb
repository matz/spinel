# instance_exec(args, &g) with a proc that arrives through a parameter
# made elsewhere (`mk`), which no trace follows to a literal, runs on the
# receiver: the site binds the receiver to the proc at run time.
class Ctx
end
def mk = ->(n) { n * 2 }
def run(g) = Ctx.new.instance_exec(3, &g)
p run(mk)
