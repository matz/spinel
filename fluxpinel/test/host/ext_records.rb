# The members of a Data and a Struct of the kernel (test/kernel/app.rb),
# read and written by a script through the table of --ext-class: each
# reader answers the member, as it does in the kernel, and a Struct's
# writer stores it.

pt = FxKernel.record_point
p pt.x, pt.y
p pt.x.sum

pr = FxKernel.record_pair
p pr.left, pr.right
pr.right = "u"
pr.left = [5]
p pr.left, pr.right
p pr.public_send(:left), pr.public_send(:right=, "v"), pr.right
