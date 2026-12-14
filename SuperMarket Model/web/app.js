(() => {
  const state = {
    session: { loggedIn: false, username: '', role: 'None', firstRun: false, today: '' },
    products: [],
    cart: [], // [{ id, name, price, stock, qty }]
    editingProductId: null,
    activeView: 'dashboard',
    activeReport: 'low-stock',
    lastBillingTotal: 0
  };

  const $ = (id) => document.getElementById(id);

  function esc(str) {
    return String(str ?? '')
      .replace(/&/g, '&amp;')
      .replace(/</g, '&lt;')
      .replace(/>/g, '&gt;')
      .replace(/"/g, '&quot;')
      .replace(/'/g, '&#39;');
  }

  function money(v) {
    return 'Rs. ' + Number(v || 0).toFixed(2);
  }

  function toast(message, type = 'success') {
    const box = $('toast-container');
    const el = document.createElement('div');
    el.className = `toast ${type}`;
    el.textContent = message;
    box.appendChild(el);
    setTimeout(() => el.remove(), 3200);
  }

  async function api(url, options = {}) {
    const res = await fetch(url, {
      headers: { 'Content-Type': 'application/json', ...(options.headers || {}) },
      ...options
    });
    const data = await res.json().catch(() => ({}));
    if (!res.ok) {
      throw new Error(data.error || `Request failed (${res.status})`);
    }
    return data;
  }

  /* ---------------- Session & Navigation ---------------- */

  async function loadSession() {
    const s = await api('/api/session');
    state.session = s;
    renderAuthGate();
  }

  function renderAuthGate() {
    const { loggedIn, username, role, firstRun, today } = state.session;
    $('first-run-banner').classList.toggle('hidden', !firstRun);
    $('today-chip').textContent = today || '';

    if (!loggedIn) {
      $('login-view').classList.remove('hidden');
      $('app-shell').classList.add('hidden');
      $('login-password').value = '';
      return;
    }

    $('login-view').classList.add('hidden');
    $('app-shell').classList.remove('hidden');
    $('sidebar-username').textContent = username;
    $('sidebar-role').textContent = role;
    $('user-avatar').textContent = (username || 'U')[0].toUpperCase();

    const isAdmin = role === 'Admin';
    document.querySelectorAll('.admin-only').forEach((el) => {
      el.classList.toggle('hidden', !isAdmin);
    });
    $('nav-users-label').textContent = isAdmin ? 'Users & Account' : 'My Account';

    if (!isAdmin && state.activeView === 'reports') {
      state.activeView = 'dashboard';
    }
    switchView(state.activeView);
  }

  const VIEW_META = {
    dashboard: ['Dashboard', 'Overview of stock, expiry alerts, and today\'s sales'],
    products: ['Products', 'Manage, search, and sort supermarket inventory'],
    billing: ['Billing / POS', 'Point of sale checkout with automatic discount and 13% VAT'],
    reports: ['Reports', 'Low-stock alerts, expiry tracking, and daily sales reports'],
    users: ['Users & Account', 'Manage staff accounts and update your password']
  };

  function switchView(view) {
    state.activeView = view;
    document.querySelectorAll('.nav-item').forEach((btn) => {
      btn.classList.toggle('active', btn.dataset.view === view);
    });
    document.querySelectorAll('.view').forEach((sec) => {
      sec.classList.toggle('hidden', sec.id !== `view-${view}`);
    });
    const [title, subtitle] = VIEW_META[view] || ['Supermarket', ''];
    $('page-title').textContent = title;
    $('page-subtitle').textContent = subtitle;

    if (view === 'dashboard') refreshDashboard();
    else if (view === 'products') refreshProducts();
    else if (view === 'billing') refreshBillingCatalog();
    else if (view === 'reports') refreshActiveReport();
    else if (view === 'users' && state.session.role === 'Admin') refreshUsers();
  }

  /* ---------------- Dashboard ---------------- */

  async function refreshDashboard() {
    try {
      const d = await api('/api/dashboard');
      $('kpi-products').textContent = d.totalProducts;
      $('kpi-units').textContent = `${d.totalUnits} total units`;
      $('kpi-value').textContent = money(d.stockValue);
      $('kpi-sales').textContent = money(d.todaySales);
      $('kpi-receipts').textContent = `${d.todayReceipts} receipt(s) · ${d.todayItemsSold} item(s)`;
      $('kpi-alerts').textContent = d.lowStock + d.expired + d.expiringSoon;
      $('kpi-alerts-sub').textContent = `${d.lowStock} low stock · ${d.expired} expired · ${d.expiringSoon} expiring`;
    } catch (err) {
      toast(err.message, 'error');
    }
  }

  /* ---------------- Products ---------------- */

  async function refreshProducts() {
    const q = encodeURIComponent($('product-search').value.trim());
    const sort = encodeURIComponent($('product-sort').value);
    try {
      const data = await api(`/api/products?q=${q}&sort=${sort}`);
      state.products = data.products || [];
      renderProductsTable();
    } catch (err) {
      toast(err.message, 'error');
    }
  }

  function productStatusBadge(p) {
    if (p.expired) return '<span class="badge badge-danger">Expired</span>';
    if (p.quantity === 0) return '<span class="badge badge-danger">Out of Stock</span>';
    if (p.quantity <= 10) return '<span class="badge badge-warn">Low Stock</span>';
    return '<span class="badge badge-ok">In Stock</span>';
  }

  function renderProductsTable() {
    const tbody = $('products-tbody');
    const empty = $('products-empty');
    const isAdmin = state.session.role === 'Admin';

    if (state.products.length === 0) {
      tbody.innerHTML = '';
      empty.classList.remove('hidden');
      return;
    }
    empty.classList.add('hidden');
    tbody.innerHTML = state.products.map((p) => `
      <tr>
        <td>#${p.id}</td>
        <td><strong>${esc(p.name)}</strong></td>
        <td>${esc(p.category)}</td>
        <td class="num">${Number(p.price).toFixed(2)}</td>
        <td class="num">${p.quantity}</td>
        <td>${esc(p.expiry)}</td>
        <td>${productStatusBadge(p)}</td>
        <td class="${isAdmin ? '' : 'hidden'}">
          <button class="btn btn-secondary btn-sm" data-edit="${p.id}">Edit</button>
          <button class="btn btn-danger-outline btn-sm" data-del="${p.id}">Delete</button>
        </td>
      </tr>
    `).join('');
  }

  function openProductModal(product = null) {
    state.editingProductId = product ? product.id : null;
    $('product-modal-title').textContent = product ? `Edit Product #${product.id}` : 'Add New Product';
    $('prod-id').value = product ? product.id : '';
    $('prod-id').disabled = Boolean(product);
    $('prod-name').value = product ? product.name : '';
    $('prod-category').value = product ? product.category : '';
    $('prod-price').value = product ? Number(product.price).toFixed(2) : '';
    $('prod-qty').value = product ? product.quantity : '';
    $('prod-expiry').value = product ? product.expiry : (state.session.today || '');
    $('product-modal').classList.remove('hidden');
    (product ? $('prod-name') : $('prod-id')).focus();
  }

  function closeProductModal() {
    $('product-modal').classList.add('hidden');
    state.editingProductId = null;
  }

  /* ---------------- Billing / POS ---------------- */

  async function refreshBillingCatalog() {
    const q = encodeURIComponent($('pos-search').value.trim());
    try {
      const data = await api(`/api/products?q=${q}`);
      state.products = data.products || [];
      renderPosCatalog();
      await syncCartPreview();
    } catch (err) {
      toast(err.message, 'error');
    }
  }

  function renderPosCatalog() {
    const grid = $('pos-product-grid');
    const empty = $('pos-empty');
    if (state.products.length === 0) {
      grid.innerHTML = '';
      empty.classList.remove('hidden');
      return;
    }
    empty.classList.add('hidden');

    grid.innerHTML = state.products.map((p) => {
      const inCart = state.cart.find((c) => c.id === p.id);
      const remaining = p.quantity - (inCart ? inCart.qty : 0);
      const disabled = p.expired || remaining <= 0;
      const note = p.expired ? 'Expired' : `${remaining} left`;
      return `
        <button type="button" class="pos-item" data-pos-add="${p.id}" ${disabled ? 'disabled' : ''}>
          <div class="pos-item-top">
            <span>#${p.id} · ${esc(p.category)}</span>
            <span>${note}</span>
          </div>
          <div class="pos-item-name">${esc(p.name)}</div>
          <div class="pos-item-price">${money(p.price)}</div>
        </button>
      `;
    }).join('');
  }

  function addToCart(productId) {
    const p = state.products.find((item) => item.id === productId);
    if (!p || p.expired || p.quantity <= 0) return;

    const existing = state.cart.find((c) => c.id === productId);
    if (existing) {
      if (existing.qty >= p.quantity) {
        toast(`Only ${p.quantity} in stock for ${p.name}`, 'error');
        return;
      }
      existing.qty += 1;
    } else {
      state.cart.push({ id: p.id, name: p.name, price: p.price, stock: p.quantity, qty: 1 });
    }
    renderPosCatalog();
    renderCart();
  }

  function updateCartQty(id, delta) {
    const idx = state.cart.findIndex((c) => c.id === id);
    if (idx < 0) return;
    const item = state.cart[idx];
    const prod = state.products.find((p) => p.id === id);
    const maxQty = prod ? prod.quantity : item.stock;

    const next = item.qty + delta;
    if (next <= 0) {
      state.cart.splice(idx, 1);
    } else if (next > maxQty) {
      toast(`Only ${maxQty} available in stock`, 'error');
      return;
    } else {
      item.qty = next;
    }
    renderPosCatalog();
    renderCart();
  }

  function renderCart() {
    const container = $('cart-items');
    const empty = $('cart-empty');

    if (state.cart.length === 0) {
      container.innerHTML = '';
      empty.classList.remove('hidden');
      $('bill-subtotal').textContent = money(0);
      $('bill-discount').textContent = '- ' + money(0);
      $('bill-vat').textContent = money(0);
      $('bill-total').textContent = money(0);
      $('bill-change').textContent = money(0);
      $('checkout-btn').disabled = true;
      state.lastBillingTotal = 0;
      return;
    }

    empty.classList.add('hidden');
    container.innerHTML = state.cart.map((c) => `
      <div class="cart-row">
        <div class="cart-row-info">
          <strong>${esc(c.name)}</strong>
          <span>${money(c.price)} each</span>
        </div>
        <div class="qty-stepper">
          <button type="button" data-cart-dec="${c.id}">-</button>
          <span>${c.qty}</span>
          <button type="button" data-cart-inc="${c.id}">+</button>
        </div>
        <strong>${money(c.price * c.qty)}</strong>
      </div>
    `).join('');

    syncCartPreview();
  }

  async function syncCartPreview() {
    if (state.cart.length === 0) return;
    try {
      const data = await api('/api/billing/preview', {
        method: 'POST',
        body: JSON.stringify({ items: state.cart.map((c) => ({ id: c.id, qty: c.qty })) })
      });
      $('bill-subtotal').textContent = money(data.subtotal);
      $('bill-discount').textContent = '- ' + money(data.discount);
      $('bill-vat').textContent = money(data.vat);
      $('bill-total').textContent = money(data.total);
      state.lastBillingTotal = data.total;
      updateChangeDisplay();
      $('checkout-btn').disabled = false;
    } catch (err) {
      toast(err.message, 'error');
    }
  }

  function updateChangeDisplay() {
    const paid = parseFloat($('bill-paid').value || '0');
    const diff = paid - state.lastBillingTotal;
    $('bill-change').textContent = money(diff > 0 ? diff : 0);
  }

  function showReceipt(receipt) {
    const line = '------------------------------------------';
    const rows = receipt.items.map((it) => {
      const name = it.name.slice(0, 18).padEnd(18, ' ');
      const qty = String(it.qty).padStart(3, ' ');
      const price = Number(it.unitPrice).toFixed(2).padStart(8, ' ');
      const tot = Number(it.lineTotal).toFixed(2).padStart(10, ' ');
      return `${name} ${qty} ${price} ${tot}`;
    }).join('\n');

    const text = [
      '               SUPERMARKET',
      '==========================================',
      `Receipt No : ${String(receipt.receiptNo).padStart(4, '0')}      Date: ${receipt.date}`,
      `Cashier    : ${receipt.cashier}`,
      line,
      'Item               Qty    Price      Total',
      line,
      rows,
      line,
      `Subtotal:                    ${Number(receipt.subtotal).toFixed(2).padStart(13, ' ')}`,
      receipt.discount > 0
        ? `Discount (5%):               ${(-receipt.discount).toFixed(2).padStart(13, ' ')}`
        : null,
      `VAT (13%):                   ${Number(receipt.vat).toFixed(2).padStart(13, ' ')}`,
      line,
      `TOTAL (Rs.):                 ${Number(receipt.total).toFixed(2).padStart(13, ' ')}`,
      `Paid:                        ${Number(receipt.paid).toFixed(2).padStart(13, ' ')}`,
      `Change:                      ${Number(receipt.change).toFixed(2).padStart(13, ' ')}`,
      '==========================================',
      '        Thank you for shopping!'
    ].filter(Boolean).join('\n');

    $('receipt-body').textContent = text;
    $('receipt-modal').classList.remove('hidden');
  }

  /* ---------------- Reports ---------------- */

  function switchReportTab(name) {
    state.activeReport = name;
    document.querySelectorAll('.tab-btn').forEach((b) => {
      b.classList.toggle('active', b.dataset.report === name);
    });
    document.querySelectorAll('.report-pane').forEach((p) => {
      p.classList.toggle('hidden', p.id !== `report-${name}`);
    });
    refreshActiveReport();
  }

  function refreshActiveReport() {
    if (state.activeReport === 'low-stock') loadLowStockReport();
    else if (state.activeReport === 'expiry') loadExpiryReport();
    else if (state.activeReport === 'daily-sales') {
      if (!$('sales-date').value) $('sales-date').value = state.session.today || '';
      loadDailySalesReport();
    }
  }

  async function loadLowStockReport() {
    const threshold = $('low-stock-threshold').value || '10';
    try {
      const data = await api(`/api/reports/low-stock?threshold=${encodeURIComponent(threshold)}`);
      const tbody = $('low-stock-tbody');
      const empty = $('low-stock-empty');
      if (!data.items.length) {
        tbody.innerHTML = '';
        empty.classList.remove('hidden');
        return;
      }
      empty.classList.add('hidden');
      tbody.innerHTML = data.items.map((p) => `
        <tr>
          <td>#${p.id}</td>
          <td><strong>${esc(p.name)}</strong></td>
          <td>${esc(p.category)}</td>
          <td class="num">${p.quantity}</td>
          <td>${p.quantity === 0
            ? '<span class="badge badge-danger">OUT OF STOCK</span>'
            : '<span class="badge badge-warn">LOW</span>'}</td>
        </tr>
      `).join('');
    } catch (err) {
      toast(err.message, 'error');
    }
  }

  async function loadExpiryReport() {
    const days = $('expiry-days').value || '30';
    try {
      const data = await api(`/api/reports/expiry?days=${encodeURIComponent(days)}`);
      const rows = [
        ...data.expired.map((x) => ({ ...x, badge: `<span class="badge badge-danger">Expired ${-x.days}d ago</span>` })),
        ...data.expiringSoon.map((x) => ({
          ...x,
          badge: x.days === 0
            ? '<span class="badge badge-warn">Expires TODAY</span>'
            : `<span class="badge badge-warn">In ${x.days} day(s)</span>`
        }))
      ];
      const tbody = $('expiry-tbody');
      const empty = $('expiry-empty');
      if (!rows.length) {
        tbody.innerHTML = '';
        empty.classList.remove('hidden');
        return;
      }
      empty.classList.add('hidden');
      tbody.innerHTML = rows.map((r) => `
        <tr>
          <td>#${r.id}</td>
          <td><strong>${esc(r.name)}</strong></td>
          <td class="num">${r.quantity}</td>
          <td>${esc(r.expiry)}</td>
          <td>${r.badge}</td>
        </tr>
      `).join('');
    } catch (err) {
      toast(err.message, 'error');
    }
  }

  async function loadDailySalesReport() {
    const date = $('sales-date').value || state.session.today || '';
    try {
      const d = await api(`/api/reports/daily-sales?date=${encodeURIComponent(date)}`);
      $('sales-summary-grid').innerHTML = `
        <div class="kpi-card"><span class="kpi-label">Receipts</span><strong class="kpi-value">${d.receipts}</strong></div>
        <div class="kpi-card"><span class="kpi-label">Items Sold</span><strong class="kpi-value">${d.items}</strong></div>
        <div class="kpi-card"><span class="kpi-label">Discounts / VAT</span><strong class="kpi-value">${money(d.discount)}</strong><span class="kpi-sub">VAT: ${money(d.vat)}</span></div>
        <div class="kpi-card"><span class="kpi-label">Total Revenue</span><strong class="kpi-value accent">${money(d.total)}</strong></div>
      `;
      const tbody = $('sales-best-tbody');
      const empty = $('sales-empty');
      if (!d.bestSellers.length) {
        tbody.innerHTML = '';
        empty.classList.remove('hidden');
        return;
      }
      empty.classList.add('hidden');
      tbody.innerHTML = d.bestSellers.map((it, idx) => `
        <tr>
          <td>${idx + 1}</td>
          <td><strong>${esc(it.name)}</strong></td>
          <td class="num">${it.qty}</td>
          <td class="num">${Number(it.revenue).toFixed(2)}</td>
        </tr>
      `).join('');
    } catch (err) {
      toast(err.message, 'error');
    }
  }

  /* ---------------- Users ---------------- */

  async function refreshUsers() {
    try {
      const data = await api('/api/users');
      $('users-tbody').innerHTML = data.users.map((u) => `
        <tr>
          <td><strong>${esc(u.username)}</strong></td>
          <td><span class="badge ${u.role === 'Admin' ? 'badge-ok' : 'badge-warn'}">${esc(u.role)}</span></td>
          <td>
            <button class="btn btn-danger-outline btn-sm" data-del-user="${esc(u.username)}">Remove</button>
          </td>
        </tr>
      `).join('');
    } catch (err) {
      toast(err.message, 'error');
    }
  }

  /* ---------------- Shutdown & Lifecycle Stream ---------------- */

  let evtSource = null;
  let isShuttingDown = false;

  function connectEvents() {
    if (isShuttingDown || typeof EventSource === 'undefined') return;
    if (evtSource) evtSource.close();
    evtSource = new EventSource('/api/events');
    evtSource.onerror = () => {
      if (isShuttingDown && evtSource) {
        evtSource.close();
      }
    };
  }

  async function shutdownApp() {
    isShuttingDown = true;
    if (evtSource) {
      evtSource.close();
      evtSource = null;
    }
    try {
      await fetch('/api/shutdown', { method: 'POST' });
    } catch (_) {
      // ignore if already closing
    }
    window.close();
    document.body.innerHTML = '<div style="padding:40px;font-family:Segoe UI,sans-serif;text-align:center;"><h2>Application Closed</h2><p>Your data has been saved. You may close this window.</p></div>';
  }

  window.addEventListener('beforeunload', () => {
    if (evtSource) evtSource.close();
  });

  /* ---------------- Event Wiring ---------------- */

  $('toggle-login-pass').addEventListener('click', () => {
    const inp = $('login-password');
    const showing = inp.type === 'text';
    inp.type = showing ? 'password' : 'text';
    $('toggle-login-pass').textContent = showing ? 'Show' : 'Hide';
  });

  $('login-form').addEventListener('submit', async (e) => {
    e.preventDefault();
    $('login-error').classList.add('hidden');
    try {
      const s = await api('/api/login', {
        method: 'POST',
        body: JSON.stringify({
          username: $('login-username').value.trim(),
          password: $('login-password').value
        })
      });
      state.session = s;
      state.activeView = 'dashboard';
      renderAuthGate();
      toast(`Welcome, ${s.username}!`);
    } catch (err) {
      $('login-error').textContent = err.message;
      $('login-error').classList.remove('hidden');
    }
  });

  $('logout-btn').addEventListener('click', async () => {
    await api('/api/logout', { method: 'POST' }).catch(() => {});
    state.cart = [];
    await loadSession();
  });

  $('exit-app-btn').addEventListener('click', shutdownApp);
  $('login-exit-btn').addEventListener('click', shutdownApp);

  document.querySelectorAll('.nav-item').forEach((btn) => {
    btn.addEventListener('click', () => switchView(btn.dataset.view));
  });

  document.querySelectorAll('[data-jump]').forEach((btn) => {
    btn.addEventListener('click', () => switchView(btn.dataset.jump));
  });

  $('dash-add-product').addEventListener('click', () => {
    switchView('products');
    openProductModal(null);
  });

  $('product-search').addEventListener('input', refreshProducts);
  $('product-sort').addEventListener('change', refreshProducts);
  $('add-product-btn').addEventListener('click', () => openProductModal(null));
  $('close-product-modal').addEventListener('click', closeProductModal);
  $('cancel-product-modal').addEventListener('click', closeProductModal);

  $('products-tbody').addEventListener('click', async (e) => {
    const editId = e.target.dataset.edit;
    const delId = e.target.dataset.del;
    if (editId) {
      const p = state.products.find((x) => x.id === Number(editId));
      if (p) openProductModal(p);
    } else if (delId) {
      const p = state.products.find((x) => x.id === Number(delId));
      if (!p || !confirm(`Delete "${p.name}" (#${p.id})?`)) return;
      try {
        await api(`/api/products/${p.id}`, { method: 'DELETE' });
        toast(`Deleted "${p.name}"`);
        refreshProducts();
      } catch (err) {
        toast(err.message, 'error');
      }
    }
  });

  $('product-form').addEventListener('submit', async (e) => {
    e.preventDefault();
    const payload = {
      id: Number($('prod-id').value),
      name: $('prod-name').value.trim(),
      category: $('prod-category').value.trim(),
      price: parseFloat($('prod-price').value),
      quantity: parseInt($('prod-qty').value, 10),
      expiry: $('prod-expiry').value
    };
    try {
      if (state.editingProductId !== null) {
        await api(`/api/products/${state.editingProductId}`, {
          method: 'PUT',
          body: JSON.stringify(payload)
        });
        toast('Product updated');
      } else {
        await api('/api/products', {
          method: 'POST',
          body: JSON.stringify(payload)
        });
        toast('Product added');
      }
      closeProductModal();
      refreshProducts();
    } catch (err) {
      toast(err.message, 'error');
    }
  });

  /* Billing events */
  $('pos-search').addEventListener('input', refreshBillingCatalog);
  $('pos-product-grid').addEventListener('click', (e) => {
    const card = e.target.closest('[data-pos-add]');
    if (card && !card.disabled) addToCart(Number(card.dataset.posAdd));
  });

  $('cart-items').addEventListener('click', (e) => {
    if (e.target.dataset.cartDec) updateCartQty(Number(e.target.dataset.cartDec), -1);
    if (e.target.dataset.cartInc) updateCartQty(Number(e.target.dataset.cartInc), 1);
  });

  $('clear-cart-btn').addEventListener('click', () => {
    state.cart = [];
    $('bill-paid').value = '';
    renderPosCatalog();
    renderCart();
  });

  $('bill-paid').addEventListener('input', updateChangeDisplay);
  $('exact-cash-btn').addEventListener('click', () => {
    $('bill-paid').value = state.lastBillingTotal.toFixed(2);
    updateChangeDisplay();
  });

  $('checkout-btn').addEventListener('click', async () => {
    const paid = parseFloat($('bill-paid').value || '0');
    try {
      const receipt = await api('/api/billing/checkout', {
        method: 'POST',
        body: JSON.stringify({
          items: state.cart.map((c) => ({ id: c.id, qty: c.qty })),
          paid
        })
      });
      state.cart = [];
      $('bill-paid').value = '';
      renderCart();
      await refreshBillingCatalog();
      showReceipt(receipt);
      toast(`Receipt #${receipt.receiptNo} saved!`);
    } catch (err) {
      toast(err.message, 'error');
    }
  });

  $('close-receipt-modal').addEventListener('click', () => $('receipt-modal').classList.add('hidden'));
  $('done-receipt-btn').addEventListener('click', () => $('receipt-modal').classList.add('hidden'));
  $('print-receipt-btn').addEventListener('click', () => window.print());

  /* Reports events */
  document.querySelectorAll('.tab-btn').forEach((b) => {
    b.addEventListener('click', () => switchReportTab(b.dataset.report));
  });
  $('run-low-stock-btn').addEventListener('click', loadLowStockReport);
  $('run-expiry-btn').addEventListener('click', loadExpiryReport);
  $('run-sales-btn').addEventListener('click', loadDailySalesReport);
  $('save-sales-btn').addEventListener('click', async () => {
    const date = $('sales-date').value || state.session.today || '';
    try {
      const res = await api('/api/reports/daily-sales/save', {
        method: 'POST',
        body: JSON.stringify({ date })
      });
      toast(`Report saved to ${res.path}`);
    } catch (err) {
      toast(err.message, 'error');
    }
  });

  /* Users & Password events */
  $('add-user-form').addEventListener('submit', async (e) => {
    e.preventDefault();
    try {
      await api('/api/users', {
        method: 'POST',
        body: JSON.stringify({
          username: $('new-user-name').value.trim(),
          role: Number($('new-user-role').value),
          password: $('new-user-pass').value
        })
      });
      $('add-user-form').reset();
      toast('User added');
      refreshUsers();
    } catch (err) {
      toast(err.message, 'error');
    }
  });

  $('users-tbody').addEventListener('click', async (e) => {
    const username = e.target.dataset.delUser;
    if (!username || !confirm(`Remove user "${username}"?`)) return;
    try {
      await api(`/api/users/${encodeURIComponent(username)}`, { method: 'DELETE' });
      toast(`User "${username}" removed`);
      refreshUsers();
    } catch (err) {
      toast(err.message, 'error');
    }
  });

  $('change-pass-form').addEventListener('submit', async (e) => {
    e.preventDefault();
    const cur = $('cur-pass').value;
    const np = $('new-pass').value;
    const cp = $('confirm-pass').value;
    if (np !== cp) {
      toast('New passwords do not match.', 'error');
      return;
    }
    try {
      await api('/api/change-password', {
        method: 'POST',
        body: JSON.stringify({ currentPassword: cur, newPassword: np })
      });
      $('change-pass-form').reset();
      toast('Password updated');
    } catch (err) {
      toast(err.message, 'error');
    }
  });

  document.addEventListener('keydown', (e) => {
    if (e.key === 'Escape') {
      closeProductModal();
      $('receipt-modal').classList.add('hidden');
    }
  });

  connectEvents();
  loadSession().catch((err) => toast(err.message, 'error'));
})();
