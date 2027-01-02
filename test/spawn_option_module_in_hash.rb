# A module's method counts as Hash's where Hash has the module, whatever other class includes it too
module Keep
  def delete(k) = self[k]
end
class Other
  include Keep
end
class Hash
  prepend Keep
end
p system("sh", "-c", "exit 0", exception: true)
