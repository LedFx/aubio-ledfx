.. _develop:

Developing with aubio
=====================

Here is a brief overview of the C library.

For the list of available functions, see the `C reference
<https://ledfx.github.io/aubio-ledfx/api/>`_.

Design Basics
-------------

The library is written in C and is optimized for speed and portability.

Objects are created by the `new_` methods, which allocate their memory. Each
successful call to `new_` should have a matching call to `del_` to deallocate
the object. The `_do` methods do not allocate. Some other methods do, for
instance `aubio_filterbank_set_mel_coeffs` and
`aubio_tempo_set_fast_response`: call them before the processing starts.

.. code-block:: C

   // new_ to create an object foobar
   aubio_foobar_t * new_aubio_foobar(void * args);
   // del_ to delete foobar
   void del_aubio_foobar (aubio_foobar_t * foobar);

The main computations are done in the `_do` methods.

.. code-block:: C

   // _do to process output = foobar(input)
   void aubio_foobar_do (aubio_foobar_t * foobar, const fvec_t * input,
       cvec_t * output);

Most parameters can be read and written at any time:

.. code-block:: C

   // _get_param to get foobar.param
   smpl_t aubio_foobar_get_a_parameter (aubio_foobar_t * foobar);
   // _set_param to set foobar.param
   uint_t aubio_foobar_set_a_parameter (aubio_foobar_t * foobar, smpl_t a_parameter);

In some cases, more functions are available:

.. code-block:: C

   // forget the past, to start on a new signal
   void aubio_foobar_reset (aubio_foobar_t * foobar);

Basic Types
-----------

.. code-block:: C

    // integers
    uint_t n = 10;                 // unsigned
    sint_t delay = -90;            // signed

    // float
    smpl_t a = -90.;               // simple precision
    lsmp_t f = 0.024;              // double precision

    // vector of floats (simple precision)
    fvec_t * vec = new_fvec(n);
    vec->data[0] = 1;
    vec->data[vec->length-1] = 1.; // vec->data has n elements
    fvec_print(vec);
    del_fvec(vec);

    // complex data
    cvec_t * fftgrain = new_cvec(n);
    fftgrain->norm[0] = 1.;        // fftgrain->norm has n/2+1 elements
    fftgrain->phas[n/2] = 3.1415;  // fftgrain->phas as well
    del_cvec(fftgrain);

    // matrix
    uint_t height = 2, length = 8;
    fmat_t * mat = new_fmat (height, length);
    mat->data[height-1][0] = 1;    // mat->data has height rows
    mat->data[0][length-1] = 10;   // mat->data[0] has length columns
    del_fmat(mat);


Computing a spectrum
--------------------

Now let's create a phase vocoder:

.. literalinclude:: ../tests/src/spectral/test-phasevoc.c
   :language: C
   :start-at: uint_t n = 6;
   :end-at: new_aubio_pvoc(win_s,hop_s)
   :dedent:

The processing loop could now look like:

.. literalinclude:: ../tests/src/spectral/test-phasevoc.c
   :language: C
   :start-at: while ( n-- ) {
   :end-before: // clean up
   :dedent:

Time to clean up the previously allocated memory:

.. literalinclude:: ../tests/src/spectral/test-phasevoc.c
   :language: C
   :start-after: // clean up
   :end-at: aubio_cleanup();
   :dedent:

See the complete example: :download:`test-phasevoc.c
<../tests/src/spectral/test-phasevoc.c>`.

.. _doxygen-documentation:

Doxygen documentation
---------------------

The API documentation of the C library is built from the headers with `Doxygen
<https://www.doxygen.nl/>`_ and is available at:

    https://ledfx.github.io/aubio-ledfx/api/

Contribute
----------

Please report issues and feature requests at the `issue tracker
<https://github.com/LedFx/aubio-ledfx/issues>`_. Patches are welcome: see
`CONTRIBUTING.md
<https://github.com/LedFx/aubio-ledfx/blob/main/CONTRIBUTING.md>`_.
