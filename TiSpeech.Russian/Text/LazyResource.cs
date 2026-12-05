namespace TiSpeech.Russian.Text;

/// <summary>
/// A bundled resource loaded once, on first use or by <see cref="Preload"/>.
/// A load that fails with an I/O or format error yields null and keeps the
/// reason in <see cref="LoadError"/>, so a damaged file takes away only what
/// it provides.
/// </summary>
public sealed class LazyResource<T> where T : class
{
    private readonly Lazy<T?> _value;
    private string? _error;

    public LazyResource(string name, Func<T> load)
    {
        Name = name;
        _value = new Lazy<T?>(() =>
        {
            try { return load(); }
            catch (Exception ex) when (ex is IOException or InvalidDataException or ArgumentException)
            {
                _error = $"{name}: {ex.Message}";
                System.Diagnostics.Trace.WriteLine($"Russian resource unavailable: {_error}");
                return null;
            }
        }, LazyThreadSafetyMode.ExecutionAndPublication);
    }

    public string Name { get; }
    public bool IsLoaded => _value.IsValueCreated;
    public T? Value => _value.Value;
    public string? LoadError => IsLoaded ? _error : null;
    public Task Preload() => Task.Run(() => _ = _value.Value);
}
