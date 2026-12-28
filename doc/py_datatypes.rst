.. default-domain:: py
.. currentmodule:: aubio

Data-types
----------

This section contains the documentation for :data:`version`,
:data:`float_type`, :class:`fvec`, and :class:`cvec`.

.. defined in rst only

.. data:: version

    The version of aubio-ledfx, as a string.

.. data:: float_type

    A string constant describing the floating-point representation used in
    :class:`fvec`, :class:`cvec`, and elsewhere in this module.

    It is ``"float32"``, and ``"float64"`` if aubio was built with
    ``-Ddouble=true``: see :ref:`py-doubleprecision`.

    .. rubric:: Examples

    >>> aubio.float_type
    'float32'
    >>> np.zeros(10).dtype
    dtype('float64')
    >>> aubio.fvec(10).dtype
    dtype('float32')
    >>> np.arange(10, dtype=aubio.float_type).dtype
    dtype('float32')

.. defined in `python/lib/aubio/__init__.py`

.. autoclass:: fvec
  :members:

.. defined in `python/ext/py-cvec.h`

.. autoclass:: cvec
  :members:
